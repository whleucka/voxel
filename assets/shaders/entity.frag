#version 330 core
// Entity boxes, lit like blocks (see block.frag) but with one light sample
// per entity instead of per vertex.
out vec4 FragColor;

in vec3 vNormal;
in vec2 vUV;
in vec3 vWorldPos;
flat in vec3 vLocalNormal;
in vec3 vLocalPos;

const vec3 BLOCK_LIGHT_COLOR = vec3(1.0, 0.80, 0.52);

uniform int   uMode;        // 0 = flat colour, 1 = block faces, 2 = item card, 3 = held slab
uniform vec3  uColor;       // sRGB, for uMode 0
uniform sampler2D uAtlas;
uniform vec2  uTileTop;     // atlas UV of each face's tile (top-left)
uniform vec2  uTileSide;
uniform vec2  uTileBottom;
uniform float uTileSpan;    // atlas UV size of one tile
uniform vec3  uCellLo;      // uMode 1: where this box sits in its block's cell
uniform vec3  uCellHi;      // (0..1), so each face shows its part of the tile

uniform float uSkyLight;    // 0..1 at the entity
uniform float uBlockLight;  // 0..1 at the entity
uniform float uHurt;        // 0..1 red tint
uniform float uBurn;        // 0..1 orange glow (set alight)
uniform float uFlash;       // 0..1 white (lit TNT blinking)
uniform bool  uGlow;        // shine at full brightness, ignoring the light
uniform float uChill;       // 0..1 icy tint (slowed by Frost)
uniform bool  uGlint;       // an enchanted item's picture (uMode 2 and 3 only)
uniform vec3  uGlintColor;  // sRGB, the enchantment's
uniform float uGlintAt;     // where the band of light is, along the picture's diagonal

uniform vec3  uSunDir;
uniform float uCloudShade;  // share of direct sun past the clouds, at the entity
uniform vec3  uSunColor;
uniform vec3  uAmbientColor;
uniform vec3  uCameraPos;
uniform bool  uUnderwater;
uniform vec3  uFogColor;
uniform float uFogStart;
uniform float uFogEnd;
uniform vec3  uWaterFogColor;
uniform float uWaterFogDensity;

const float ITEM_PIXELS = 32.0; // an item picture's width

// 1 where the picture in `tile` has no pixel at `px` (or it's past the edge).
float clearAt(vec2 tile, vec2 px) {
    if (min(px.x, px.y) < 0.0 || max(px.x, px.y) >= ITEM_PIXELS) return 1.0;
    return textureLod(uAtlas, tile + (px + 0.5) / ITEM_PIXELS * uTileSpan, 0.0).a < 0.5 ? 1.0 : 0.0;
}

void main() {
    vec3 base;
    vec3 glint = vec3(0.0);
    float band = 0.0, rim = 0.0;
    if (uMode == 0) {
        base = pow(uColor, vec3(2.2)); // sRGB in, linear for lighting
    } else {
        // Item cards only show their front and back.
        if (uMode == 2 && abs(vLocalNormal.z) < 0.5) discard;
        // A held slab (3) wears one picture on every face, walls included.
        vec2 tile = uMode == 3            ? uTileSide
                  : vLocalNormal.y > 0.5  ? uTileTop
                  : vLocalNormal.y < -0.5 ? uTileBottom
                                          : uTileSide;
        vec2 uv = vUV;
        if (uMode == 1) {
            // The face's part of the tile, as a block's would be: the same
            // mapping as the unit cube's UVs, but across the whole cell.
            vec3 p = mix(uCellLo, uCellHi, vLocalPos);
            vec3 n = vLocalNormal;
            uv = n.x >  0.5 ? vec2(1.0 - p.z, 1.0 - p.y)
               : n.x < -0.5 ? vec2(p.z, 1.0 - p.y)
               : n.z >  0.5 ? vec2(p.x, 1.0 - p.y)
               : n.z < -0.5 ? vec2(1.0 - p.x, 1.0 - p.y)
               : n.y >  0.5 ? vec2(p.x, p.z)
                            : vec2(p.x, 1.0 - p.z);
        }
        vec4 tex = texture(uAtlas, tile + clamp(uv, 0.001, 0.999) * uTileSpan);
        if (tex.a < 0.5) discard;
        base = tex.rgb;
        if (uGlint && uMode >= 2) {
            // The picture keeps its own colours under a faint wash. What
            // glows is its rim (the pixels at its outline, and so a slab's
            // sides), and a band that runs from the bottom left (handles) to
            // the top right (blades), whole pixels at a time.
            glint = pow(uGlintColor, vec3(2.2));
            float luma = dot(base, vec3(0.2126, 0.7152, 0.0722));
            base = mix(base, glint * (0.10 + 1.5 * luma), 0.18);
            vec2 px = floor(clamp(uv, 0.001, 0.999) * ITEM_PIXELS);
            rim = max(max(clearAt(tile, px + vec2(1.0, 0.0)), clearAt(tile, px - vec2(1.0, 0.0))),
                      max(clearAt(tile, px + vec2(0.0, 1.0)), clearAt(tile, px - vec2(0.0, 1.0))));
            float along = (px.x + ITEM_PIXELS - 1.0 - px.y) / (2.0 * ITEM_PIXELS - 2.0);
            band = 1.0 - smoothstep(0.0, 0.17, abs(along - uGlintAt));
        }
    }

    float faceShade;
    if      (vNormal.y >  0.5)     faceShade = 1.00;
    else if (vNormal.y < -0.5)     faceShade = 0.50;
    else if (abs(vNormal.x) > 0.5) faceShade = 0.70;
    else                           faceShade = 0.80;

    float diffuse = max(dot(vNormal, uSunDir), 0.0);
    vec3  lighting = uAmbientColor + diffuse * uCloudShade * uSunColor;
    vec3  skyLit = lighting * mix(0.05, 1.0, uSkyLight);
    float bl = uBlockLight * uBlockLight * (3.0 - 2.0 * uBlockLight);
    vec3  lightLevel = max(skyLit, BLOCK_LIGHT_COLOR * bl);

    vec3 color = base * lightLevel * faceShade;
    if (uGlint && uMode >= 2) { // lights itself a little, so it shows at night
        vec3 lit = max(lightLevel, vec3(0.45));
        color = mix(color, glint * lit, 0.6 * rim);
        color = mix(color, min(glint * 2.2, vec3(1.0)) * lit, 0.75 * band); // hotter, not whiter
    }
    if (uChill > 0.0) {
        // Iced over: its own light and dark in blue, with frost settled on top.
        float luma = dot(base, vec3(0.2126, 0.7152, 0.0722));
        vec3 ice = mix(vec3(0.13, 0.45, 0.88), vec3(0.65, 0.93, 1.0), sqrt(luma));
        if (vNormal.y > 0.5) ice = vec3(0.80, 0.94, 1.0);
        color = mix(color, ice * max(lightLevel, vec3(0.16)) * faceShade, uChill);
    }
    color = mix(color, vec3(0.75, 0.04, 0.04) * max(lightLevel, vec3(0.25)), uHurt);
    color = mix(color, vec3(1.0, 0.55, 0.12), uBurn); // fire lights itself
    color = mix(color, vec3(1.0), uFlash);
    if (uGlow) color = base; // glowing eyes: unlit, so they read in the dark

    float dist = length(vWorldPos - uCameraPos);
    if (uUnderwater) {
        float f = clamp(1.0 - exp(-uWaterFogDensity * dist), 0.0, 1.0);
        color = mix(color, uWaterFogColor, f);
    } else {
        float f = clamp((dist - uFogStart) / (uFogEnd - uFogStart), 0.0, 1.0);
        color = mix(color, uFogColor, f);
    }
    FragColor = vec4(color, 1.0);
}
