/**
 * @file audio_clock.cpp
 * @brief The CTS for a pixel clock: see `audio_clock.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/hdmi/audio_clock.hpp"

#include <limits>

namespace kms {

namespace {

/// Half of `kAudioClockFsMultiple`: `64`. `AudioCts()` adds `64` times the
/// sample rate, half its divisor, before it divides, so CTS rounds to the
/// nearest whole number rather than down.
constexpr std::uint64_t kCtsRounding = kAudioClockFsMultiple / 2;

}  // namespace

std::uint32_t AudioCts(const AudioClock &clock) {
  if (clock.sample_rate == 0) {
    return 0;
  }
  const std::uint64_t rounding = kCtsRounding * clock.sample_rate;
  // The TMDS rate times N must not wrap (INT30-C). The TMDS rate stays below
  // 1 GHz and N has 20 bits, far inside 64 bits, and the check holds that
  // for any input.
  if (clock.acr_n != 0 &&
      clock.tmds_hz > (std::numeric_limits<std::uint64_t>::max() - rounding) / clock.acr_n) {
    return 0;
  }
  const std::uint64_t cts = (clock.tmds_hz * clock.acr_n + rounding) / (kAudioClockFsMultiple * clock.sample_rate);
  return cts > std::numeric_limits<std::uint32_t>::max() ? 0 : static_cast<std::uint32_t>(cts);
}

}  // namespace kms
