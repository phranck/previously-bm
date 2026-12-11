/**
 * @file test_tone.cpp
 * @brief The Control Board's test tone, made a piece at a time: see
 *        `test_tone.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/sound/test_tone.hpp"

#include "core/memory/span_at.hpp"
#include "emulator/previous/sound/sound_pacing.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace prvsly {

namespace {

/// A sine's full turn, in radians: 2 pi. The tone's phase stays below it.
constexpr double kFullTurn = 2.0 * std::numbers::pi;

}  // namespace

void TestTone::Start(unsigned rate) {
  m_nLeft = rate * kToneSeconds;
  m_fPhase = 0.0;
  m_fStep = rate == 0 ? 0.0 : kFullTurn * kToneHz / rate;
}

unsigned TestTone::Fill(std::span<std::int16_t> samples) {
  const auto frames = static_cast<unsigned>(std::min<std::size_t>(samples.size() / kSoundChannels, m_nLeft));
  for (std::size_t frame = 0; frame < frames; ++frame) {
    const auto value = static_cast<std::int16_t>(std::sin(m_fPhase) * kToneAmplitude);
    for (std::size_t channel = 0; channel < kSoundChannels; ++channel) {
      At(samples, (frame * kSoundChannels) + channel) = value;
    }
    m_fPhase = std::fmod(m_fPhase + m_fStep, kFullTurn);
  }
  m_nLeft -= frames;
  return frames;
}

}  // namespace prvsly
