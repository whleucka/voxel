#version 330 core
out vec4 FragColor;

in vec3 vNormal;
in vec2 vBaseUV;
in vec2 vTileOffset;
in vec2 vTileSpan;
in vec3 vWorldPos;
in vec4 vLightSpacePos;
in float vAO;
in float vSkyLight;
in float vBlockLight;
// Per-block alpha cutoff, looked up from the block's cutout class in block.vert.
// 0.0 for everything that is not a leaf.
flat in float vCutoutThreshold;
// Lava (its tile, spotted in block.vert): lit by itself, its surface creeping.
flat in int vLava;
// The sides of falling water (its own tile, spotted in block.vert): they run down.
flat in int vWaterFall;

// Warm colour cast of block light sources (torches, glowstone, lava).
const vec3 BLOCK_LIGHT_COLOR = vec3(1.0, 0.80, 0.52);

uniform sampler2D uTexture;
uniform float uAlpha;
uniform vec3 uCameraPos;
uniform bool uUnderwater;
uniform float uTime;       // seconds, for the water's ripples and lava's flow

// Directional lighting
uniform vec3 uSunDir;        // normalized sun direction (points toward sun)
uniform vec3 uSunColor;      // sun color * intensity
uniform vec3 uAmbientColor;  // ambient (sky + bounce) color

// Atmospheric fog (above water)
uniform vec3  uFogColor;
uniform float uFogStart;
uniform float uFogEnd;

// Underwater fog
uniform vec3  uWaterFogColor;   // time-of-day adjusted in renderer
uniform float uWaterFogDensity;

// Shadow mapping
uniform sampler2DShadow uShadowMap;
uniform bool uShadowsEnabled;

// Cloud shadows: which columns hold cloud, mapped over the cloud grid. The
// CPU twin is CloudShadowMap::shadeAt (cloud_shadow.hpp); keep them in step.
uniform sampler2D uCloudShadow;
uniform bool  uCloudShadows;
uniform vec2  uCloudOrigin;  // world x,z of the map's corner, drift included
uniform float uCloudSpan;    // the map's width in blocks
uniform float uCloudBase;    // world y of the cloud band's underside

// The share of direct sun that gets past the clouds to p (1 = all of it).
float cloudShade(vec3 p) {
    if (!uCloudShadows || uSunDir.y < 0.02) return 1.0;
    float t = (uCloudBase - p.y) / uSunDir.y;
    if (t < 0.0) return 1.0; // above the band
    vec2 at = p.xz + uSunDir.xz * t;
    float c = texture(uCloudShadow, (at - uCloudOrigin) / uCloudSpan).r;
    c = smoothstep(0.3, 0.7, c);
    return 1.0 - c * smoothstep(0.02, 0.2, uSunDir.y) * 0.85;
}

// ── Shadow calculation with PCF ─────────────────────────────────────────
uniform mat4 uLightSpaceMatrix;

float calcShadow() {
    if (!uShadowsEnabled) return 1.0;

    // Normal offset: push the sample point away from the surface along
    // its normal before projecting into light space.  This eliminates
    // self-shadowing artifacts (shimmering slivers at block bases) by
    // ensuring the lookup point is clearly on the lit side of the geometry.
    float NdotL = dot(vNormal, uSunDir);
    float normalOffsetScale = clamp(1.0 - NdotL, 0.0, 1.0) * 0.4 + 0.05;
    vec3 offsetPos = vWorldPos + vNormal * normalOffsetScale;

    // Project the offset position into light space
    vec4 lsPos = uLightSpaceMatrix * vec4(offsetPos, 1.0);
    vec3 projCoords = lsPos.xyz / lsPos.w;
    // Transform from [-1,1] to [0,1] for texture lookup
    projCoords = projCoords * 0.5 + 0.5;

    // Fragments outside the shadow map are fully lit
    if (projCoords.x < 0.0 || projCoords.x > 1.0 ||
        projCoords.y < 0.0 || projCoords.y > 1.0 ||
        projCoords.z > 1.0)
        return 1.0;

    // Small residual bias on top of the polygon offset + normal offset
    float bias = max(0.001 * (1.0 - NdotL), 0.0002);
    float currentDepth = projCoords.z - bias;

    // 3x3 PCF (percentage-closer filtering) for soft shadow edges
    float shadow = 0.0;
    vec2 texelSize = 1.0 / vec2(textureSize(uShadowMap, 0));
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            vec3 sampleCoord = vec3(projCoords.xy + vec2(x, y) * texelSize, currentDepth);
            shadow += texture(uShadowMap, sampleCoord);
        }
    }
    shadow /= 9.0;

    return shadow;
}

// ── Water ripples ────────────────────────────────────────────────────────
// A few sine waves running across the surface in different directions. The
// surface stays flat (the mesh doesn't move); only the way it takes the
// light ripples: its tilt shades it and throws back glints of the sun.
// Returns the slope of the surface (d height / d x, d height / d z) and, in
// `height`, how high the ripples stand here (-1..1).
vec2 rippleSlope(vec2 p, float t, out float height) {
    const vec2  DIR[4]   = vec2[4](vec2(0.80, 0.60), vec2(-0.55, 0.83),
                                   vec2(0.20, -0.98), vec2(-0.93, -0.37));
    const float FREQ[4]  = float[4](1.9, 2.7, 4.3, 6.1);
    const float SPEED[4] = float[4](1.3, 1.7, 2.3, 2.9);
    const float AMP[4]   = float[4](0.030, 0.022, 0.012, 0.008);
    vec2 slope = vec2(0.0);
    height = 0.0;
    for (int i = 0; i < 4; ++i) {
        float phase = dot(DIR[i], p) * FREQ[i] + t * SPEED[i];
        slope  += DIR[i] * FREQ[i] * AMP[i] * cos(phase);
        height += sin(phase) * AMP[i];
    }
    height /= 0.072; // the sum of AMP: -1..1
    return slope;
}

// ── Atlas sampling ───────────────────────────────────────────────────────
// A tile repeats across a merged face (and drifts on water and lava), so its
// coordinate is wrapped with fract(). The mip level must come from the
// coordinate before wrapping: at the wrap it jumps from 1 to 0, which the GPU
// would read as the tile shrinking to a pixel, and pick the smallest mip, where
// the neighbouring tiles bleed in, drawing a thin line along every wrap.
vec4 atlasSample(vec2 uv) {
    vec2 dx = dFdx(uv) * vTileSpan, dy = dFdy(uv) * vTileSpan;
    return textureGrad(uTexture, vTileOffset + fract(uv) * vTileSpan, dx, dy);
}

// ── Lava ─────────────────────────────────────────────────────────────────
// Drawn from noise, not from its tile (the tile is its icon), so it never
// repeats and keeps moving: dark plates of crust drift on molten rock, a
// bright seam round each, the hottest spots welling up yellow and breathing.
// It is snapped to sixteen pixels a block, so it reads as pixel art like the
// rest. No sun, shadow or AO: it is the light.
// tools/lava_preview.py is its twin, for trying out a change to the look.

// An integer hash of a lattice point: a float one loses its precision far
// from the origin, and shows the lattice in lines.
float lavaHash(vec2 p) {
    uvec2 q = uvec2(ivec2(p)) * uvec2(1597334673u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334673u;
    return float(n) * (1.0 / 4294967295.0);
}

float lavaNoise(vec2 p) {
    vec2 i = floor(p), f = p - i;
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(lavaHash(i), lavaHash(i + vec2(1.0, 0.0)), u.x),
               mix(lavaHash(i + vec2(0.0, 1.0)), lavaHash(i + vec2(1.0, 1.0)), u.x), u.y);
}

// Three octaves, each turned against the last so the lattice doesn't show.
float lavaFbm(vec2 p) {
    float v = 0.0, a = 0.5;
    for (int i = 0; i < 3; ++i) {
        v += a * lavaNoise(p);
        p = vec2(1.6 * p.x + 1.2 * p.y + 17.0, -1.2 * p.x + 1.6 * p.y + 9.0);
        a *= 0.5;
    }
    return v / 0.875;
}

// `face`: where on its face this is, in blocks, laid out by world position
// (each cell of lava is its own box), so the pattern runs on across blocks and
// down a flow's steps. A side face pours downward; a top creeps.
vec3 lavaColor(vec2 face, bool side, float t) {
    vec2 px = floor(face * 16.0);
    vec2 q = (px + 0.5) / 16.0;
    q += side ? vec2(0.0, t * 0.3) : -t * vec2(0.045, 0.03);
    // The crust is carried on something thick, so it bends as it goes.
    vec2 w = vec2(lavaFbm(q * 0.45 + vec2(t * 0.03, 0.0)),
                  lavaFbm(q * 0.45 + vec2(5.2, -t * 0.025)));
    vec2 p = q + w * 1.6;
    float crustN = lavaFbm(p * 1.15);
    float heatN  = lavaFbm(p * 1.9 + vec2(3.1 + t * 0.06, -1.7));

    const vec3 MOLTEN_LO  = vec3(0.62, 0.11, 0.02);
    const vec3 MOLTEN_MID = vec3(0.88, 0.30, 0.04);
    const vec3 MOLTEN_HI  = vec3(1.00, 0.62, 0.14);
    const vec3 WHITE_HOT  = vec3(1.00, 0.90, 0.48);
    vec3 c = mix(MOLTEN_LO, MOLTEN_MID, smoothstep(0.25, 0.55, heatN));
    c = mix(c, MOLTEN_HI, smoothstep(0.55, 0.80, heatN));
    float pulse = 0.5 + 0.5 * sin(t * 1.4 + q.x * 0.9 + q.y * 0.7);
    c = mix(c, WHITE_HOT, smoothstep(0.74, 0.92, heatN) * (0.55 + 0.45 * pulse));
    // A bright seam just outside each plate, then the plate itself.
    float rim = smoothstep(0.48, 0.54, crustN) * (1.0 - smoothstep(0.54, 0.58, crustN));
    c = mix(c, MOLTEN_HI, rim * 0.6);
    vec3 crust = mix(vec3(0.30, 0.06, 0.03), vec3(0.16, 0.035, 0.03),
                     smoothstep(0.60, 0.78, crustN));
    c = mix(c, crust, smoothstep(0.56, 0.60, crustN));
    // A little grain per pixel, like the hand-drawn tiles have.
    c *= 0.94 + 0.12 * lavaHash(px + vec2(7.0, 13.0));
    // The colours above are as they're meant to look on screen; the shader
    // works in linear light (the framebuffer re-encodes it, as it does the
    // atlas's sRGB tiles), so take them back to linear.
    return pow(c, vec3(2.2));
}

void main() {
    if (vLava == 1) {
        // The coordinates that run across this face, so the flow is
        // continuous from block to block.
        bool side = abs(vNormal.y) < 0.5;
        vec2 face = !side ? vWorldPos.xz
                  : abs(vNormal.x) > 0.5 ? vWorldPos.zy : vWorldPos.xy;
        vec3 color = lavaColor(face, side, uTime);
        // It lights itself, but its faces still take a little shade, so a
        // pool's edge and a flow's steps keep their shape.
        color *= vNormal.y > 0.5 ? 1.0 : vNormal.y < -0.5 ? 0.62 : 0.80;
        float dist = length(vWorldPos - uCameraPos);
        if (uUnderwater) {
            float f = clamp(1.0 - exp(-uWaterFogDensity * dist), 0.0, 1.0);
            color = mix(color, uWaterFogColor, f);
        } else {
            // Fog, but gentler than for lit blocks: a glow carries.
            float f = clamp((dist - uFogStart) / (uFogEnd - uFogStart), 0.0, 1.0);
            color = mix(color, uFogColor, f * 0.8);
        }
        FragColor = vec4(color, 1.0);
        return;
    }

    // Water is the only thing drawn in the blended pass (uAlpha < 1).
    bool  water    = uAlpha < 1.0;
    bool  surface  = water && vNormal.y > 0.5;
    vec3  N        = vNormal;
    float ripple   = 0.0;
    vec2  uvShift  = vec2(0.0);
    if (water) {
        vec2 slope = rippleSlope(vWorldPos.xz, uTime, ripple);
        if (surface) N = normalize(vec3(-slope.x, 1.0, -slope.y));
        // The tile drifts slowly and wobbles with the waves, so its pattern
        // flows instead of sitting still.
        uvShift = uTime * vec2(0.035, 0.022) + slope * 0.6;
        // Down the sides of a fall, fast, and no drift across: it pours.
        if (vWaterFall == 1 && !surface) uvShift = vec2(0.0, -uTime * 1.4);
    }

    vec4 texColor = atlasSample(vBaseUV + uvShift);

    // ── Alpha cutout ──────────────────────────────────────────────────────
    // Turns the soft edges of the leaf art into see-through holes.  Only leaves
    // carry a non-zero threshold: the test cannot be global, because the water
    // tile is a uniform alpha 0.6 and any cut that opens up the leaves would
    // erase every water surface in the world.
    if (texColor.a < vCutoutThreshold) discard;

    // ── Face-based ambient occlusion (Minecraft-style depth cue) ─────────
    // Gives constant geometric depth even when the sun is on the horizon.
    float faceShade;
    if      (vNormal.y >  0.5) faceShade = 1.00;   // top    (+Y) – brightest
    else if (vNormal.y < -0.5) faceShade = 0.50;   // bottom (-Y) – darkest
    else if (abs(vNormal.x) > 0.5) faceShade = 0.70; // left / right
    else                            faceShade = 0.80; // front / back

    // ── Directional (sun/moon) diffuse ────────────────────────────────────
    float diffuse = max(dot(N, uSunDir), 0.0);

    // Apply shadow: only the directional (sun) component is shadowed.
    // Ambient light is unaffected — shadowed areas still receive ambient.
    float shadow = calcShadow() * cloudShade(vWorldPos);
    vec3  lighting = uAmbientColor + shadow * diffuse * uSunColor;

    // Sky light: day/night colour (uAmbient + sun) × spatial sky visibility.
    // 0 = deep cave (5% brightness), 15 = full sky (100%).
    float skyLightFactor = mix(0.05, 1.0, vSkyLight);
    vec3  skyLit = lighting * skyLightFactor;

    // Block light: warm, unshadowed, and independent of time of day, so torches
    // glow at night and in caves. Smoothstep curve gives a natural falloff.
    float bl = vBlockLight * vBlockLight * (3.0 - 2.0 * vBlockLight);
    vec3  blockLit = BLOCK_LIGHT_COLOR * bl;

    // Take the brighter of the two per channel (avoids double-counting).
    vec3 lightLevel = max(skyLit, blockLit);

    vec3 finalColor = texColor.rgb * lightLevel * faceShade * vAO;

    // Ripples: crests a touch brighter than troughs, and the sun glinting
    // off the slopes that face it, only where sunlight reaches the water.
    float glint = 0.0;
    if (surface) {
        finalColor *= 1.0 + 0.08 * ripple;
        vec3 viewDir = normalize(uCameraPos - vWorldPos);
        vec3 halfway = normalize(uSunDir + viewDir);
        glint = pow(max(dot(N, halfway), 0.0), 90.0) * shadow * vSkyLight *
                step(0.0, uSunDir.y);
        finalColor += uSunColor * glint * 0.6;
    }

    // ── Fog ───────────────────────────────────────────────────────────────
    float dist = length(vWorldPos - uCameraPos);

    if (uUnderwater) {
        // Exponential underwater fog
        float fogFactor = 1.0 - exp(-uWaterFogDensity * dist);
        fogFactor = clamp(fogFactor, 0.0, 1.0);
        finalColor = mix(finalColor, uWaterFogColor, fogFactor);
    } else {
        // Linear atmospheric fog – starts at uFogStart, full at uFogEnd
        float fogFactor = clamp((dist - uFogStart) / (uFogEnd - uFogStart), 0.0, 1.0);
        finalColor = mix(finalColor, uFogColor, fogFactor);
    }

    // ── Water surface: Fresnel opacity + blue-green tint ──────────────────
    // Applies to water's top and side faces (water viewed from the air), so
    // the wall of a hole dug in the sea reads as water like the surface does,
    // not as a faint grey film. The underside, seen from below, keeps its own.
    float finalAlpha = texColor.a * uAlpha;
    if (uAlpha < 1.0 && vNormal.y > -0.5) {
        // Fresnel: looking straight down → see-through; grazing angle → opaque
        vec3  viewDir = normalize(uCameraPos - vWorldPos);
        float NdotV   = clamp(dot(N, viewDir), 0.0, 1.0);
        float fresnel = pow(1.0 - NdotV, 2.5);
        finalAlpha = clamp(mix(uAlpha, 0.96, fresnel), 0.0, 1.0);
        // A side face is the wall of a hole: behind it is the whole sea, not
        // a thin film, so it is near opaque even seen straight on.
        if (vNormal.y < 0.5) finalAlpha = max(finalAlpha, 0.92);

        // Subtle blue-green tint – quadratic ambient scaling so it
        // nearly vanishes at night (linear was still ~6-16% teal after sRGB gamma).
        float brightness = clamp(length(uAmbientColor) * 3.5, 0.0, 1.0);
        brightness = brightness * brightness;           // quadratic drop-off
        // ...and only as bright as the light where the water is: daylight
        // reaches a cave pool only as far as the sky does, and a crystal or
        // torch tints it near the light, so dark cave water stays dark.
        brightness = max(brightness * vSkyLight, bl);
        vec3  waterTint  = vec3(0.04, 0.26, 0.38) * brightness;
        finalColor = mix(finalColor, waterTint, 0.28 * brightness);
        finalAlpha = max(finalAlpha, glint); // a glint isn't see-through
    }

    FragColor = vec4(finalColor, finalAlpha);
}
