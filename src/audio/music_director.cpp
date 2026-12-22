#include "audio/music_director.hpp"
#include <algorithm>

MusicTrack musicTrackAt(float day_fraction) {
  const float hour = day_fraction * 24.0f;
  if (hour < 5.0f || hour >= 20.0f) return MusicTrack::Night;
  if (hour < 9.0f) return MusicTrack::Morning;
  return hour < 17.0f ? MusicTrack::Day : MusicTrack::Evening;
}

namespace {
constexpr auto kDanger = static_cast<std::size_t>(MusicTrack::Danger);
} // namespace

void MusicDirector::updateDanger(const MusicInput &in, float dt, MusicOutput &out) {
  if (in.in_world && in.danger) {
    danger_for += dt;
    if (danger_for >= kDangerOnsetSeconds) danger_hold = kDangerHoldSeconds;
  } else {
    danger_for = 0.0f;
    danger_hold = in.in_world ? std::max(danger_hold - dt, 0.0f) : 0.0f;
  }

  if (danger_hold > 0.0f) {
    if (!playing[kDanger]) {
      playing[kDanger] = true;
      gain[kDanger] = 0.0f;
      out.start[kDanger] = true;
    }
    gain[kDanger] = std::min(gain[kDanger] + dt / kDangerFadeInSeconds, 1.0f);
  } else if (playing[kDanger]) {
    const float seconds = in.in_world ? kDangerFadeOutSeconds : kLeaveFadeSeconds;
    gain[kDanger] = std::max(gain[kDanger] - dt / seconds, 0.0f);
    if (gain[kDanger] <= 0.0f) {
      playing[kDanger] = false;
      out.stop[kDanger] = true;
    }
  }
}

MusicOutput MusicDirector::update(const MusicInput &in) {
  MusicOutput out;
  const float volume = std::clamp(in.volume, 0.0f, 1.0f);

  if (volume <= 0.0f) {
    for (std::size_t t = 0; t < kMusicTrackCount; ++t) {
      out.stop[t] = playing[t];
      playing[t] = false;
      gain[t] = 0.0f;
    }
    wanted.reset();
    gap.reset();
    danger_for = danger_hold = 0.0f;
    return out;
  }

  const float dt = std::max(in.dt, 0.0f);

  for (std::size_t t = 0; t < kMusicTrackCount; ++t) {
    if (t == kDanger || !in.ended[t] || !playing[t]) continue; // danger loops
    playing[t] = false;
    gain[t] = 0.0f;
    out.stop[t] = true;
    if (wanted && static_cast<std::size_t>(*wanted) == t) {
      std::uniform_real_distribution<float> length(kMinGapSeconds, kMaxGapSeconds);
      gap = length(rng);
    }
  }

  updateDanger(in, dt, out);
  const float calm = 1.0f - gain[kDanger];

  std::optional<MusicTrack> now_wanted;
  if (in.in_world) now_wanted = musicTrackAt(in.day_fraction);
  if (now_wanted != wanted) {
    wanted = now_wanted;
    gap.reset();
    // Only a crossfade if the other track can still be heard. Set here so a
    // track that's fading back in, with no restart, gets the same speed.
    const bool audible = std::any_of(gain.begin(), gain.begin() + kDanger,
                                     [](float g) { return g > 0.0f; });
    fade_in_seconds = audible ? kCrossfadeSeconds : kFadeInSeconds;
  }

  if (gap && calm > 0.0f) { // the silence waits for the danger to pass
    *gap -= dt;
    if (*gap <= 0.0f) {
      gap.reset();
      fade_in_seconds = kFadeInSeconds;
    }
  }

  if (wanted && !gap) {
    const auto t = static_cast<std::size_t>(*wanted);
    if (!playing[t]) {
      playing[t] = true;
      gain[t] = 0.0f;
      out.start[t] = true;
    }
  }

  const float fade_out_seconds = in.in_world ? kCrossfadeSeconds : kLeaveFadeSeconds;
  for (std::size_t t = 0; t < kMusicTrackCount; ++t) {
    if (!playing[t] || t == kDanger) continue;
    if (wanted && static_cast<std::size_t>(*wanted) == t) {
      gain[t] = std::min(gain[t] + dt / fade_in_seconds, 1.0f);
    } else {
      gain[t] = std::max(gain[t] - dt / fade_out_seconds, 0.0f);
      if (gain[t] <= 0.0f) {
        playing[t] = false;
        out.stop[t] = true;
      }
    }
    out.gain[t] = gain[t] * calm * volume;
    out.paused[t] = playing[t] && calm <= 0.0f;
  }
  out.gain[kDanger] = gain[kDanger] * volume;
  return out;
}
