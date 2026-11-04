/**
 * @file sound_pacing.cpp
 * @brief The NeXT's sound kept to the output's pace: see `sound_pacing.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/sound/sound_pacing.hpp"

#include "core/memory/span_at.hpp"

#include <algorithm>
#include <array>
#include <bit>

namespace prvsly {

namespace {

/// The output has almost run dry below this part of its latency: `8`, an
/// eighth, below which `SoundPacing::Frames()` stretches the pieces. The Pi
/// 5's HDMI takes 32 ms at a time, which with the default 120 ms latency is
/// still more than a transfer below half full. A smaller part stretches
/// later, a larger one sooner.
constexpr unsigned kDryPart = 8;
/// The output tells Previous it holds something once over this part of its
/// latency: `2`, half (`SoundPacing::QueuedBytes()`), and silence fills it
/// up to the same half (`SoundPacing::SilenceFrames()`).
constexpr unsigned kHalfPart = 2;
/// The fraction's bits of a position between two frames: `16`, so a
/// position is 16.16 fixed point in `ResampleFrames()`.
constexpr unsigned kFractionBits = 16;
/// Those bits: `0xFFFF`.
constexpr std::uint32_t kFractionMask = 0xFFFFU;
/// A byte's bits: `8`, the high byte's shift in `FromBigEndian()`.
constexpr unsigned kBitsPerByte = 8;
/// A 16-bit sample's bytes: `2`.
constexpr std::size_t kSampleBytes = 2;

}  // namespace

void SoundPacing::Open(SoundOutput output) {
  m_nRate = output.rate;
  m_nLatency = output.latency;
  m_fCarry = 0.0;
}

unsigned SoundPacing::Held(OutputRoom room) const {
  return room.free < m_nLatency ? m_nLatency - room.free : 0;
}

unsigned SoundPacing::Frames(unsigned frames, OutputRoom room) {
  if (frames < 2 || m_nRate == 0) {
    return frames;
  }
  const double scale = static_cast<double>(m_nRate) / kNextSoundRate;
  const unsigned held = Held(room);
  const unsigned dry = m_nLatency / kDryPart;
  unsigned want = 0;
  if (held < dry) {
    const auto exact = static_cast<unsigned>(frames * scale);
    want = exact + 1 + (exact * (dry - held) / dry);
    m_fCarry = 0.0;
  } else {
    const double exact = (frames * scale) + m_fCarry;
    want = static_cast<unsigned>(exact);
    m_fCarry = exact - want;
  }
  return std::min(want, static_cast<unsigned>(kSoundPieceFramesMax));
}

int SoundPacing::QueuedBytes(OutputRoom room) const {
  const unsigned held = Held(room);
  if (m_nRate == 0 || held <= m_nLatency / kHalfPart) {
    return 0;
  }
  const std::uint64_t next_frames = static_cast<std::uint64_t>(held) * kNextSoundRate / m_nRate;
  return static_cast<int>(next_frames * kNextFrameBytes);
}

unsigned SoundPacing::SilenceFrames(OutputRoom room) const {
  const unsigned half = m_nLatency / kHalfPart;
  return m_nRate != 0 && room.free > half ? room.free - half : 0;
}

void ResampleFrames(std::span<const std::int16_t> in, std::span<std::int16_t> out) {
  const std::size_t frames = in.size() / kSoundChannels;
  const std::size_t want = out.size() / kSoundChannels;
  if (frames == 0) {
    std::ranges::fill(out, std::int16_t{0});
    return;
  }
  for (std::size_t frame = 0; frame < want; ++frame) {
    // The position in IN, 16.16 fixed point: the first frame on the first,
    // the last on the last.
    const std::uint64_t position = want > 1 ? ((static_cast<std::uint64_t>(frame) * (frames - 1)) << kFractionBits) / (want - 1) : 0;
    const std::size_t from = position >> kFractionBits;
    const auto fraction = static_cast<std::int64_t>(position & kFractionMask);
    for (std::size_t channel = 0; channel < kSoundChannels; ++channel) {
      // 64 bits: a step across the whole range times a fraction near 1 is
      // more than 32 bits hold (SEI CERT INT32-C).
      const std::int64_t here = At(in, (from * kSoundChannels) + channel);
      const std::int64_t next = from + 1 < frames ? At(in, ((from + 1) * kSoundChannels) + channel) : here;
      At(out, (frame * kSoundChannels) + channel) =
          static_cast<std::int16_t>(here + (((next - here) * fraction) >> kFractionBits));  // NOLINT(bugprone-signed-bitwise): C++20 shifts a negative value as a division rounding down, as the interpolation wants
    }
  }
}

void FromBigEndian(std::span<const std::uint8_t> bytes, std::span<std::int16_t> samples) {
  for (std::size_t sample = 0; sample < samples.size(); ++sample) {
    const unsigned high = At(bytes, sample * kSampleBytes);
    const unsigned low = At(bytes, (sample * kSampleBytes) + 1);
    At(samples, sample) = std::bit_cast<std::int16_t>(static_cast<std::uint16_t>((high << kBitsPerByte) | low));
  }
}

void ScaleVolume(std::span<std::int16_t> samples, unsigned volume, unsigned most) {
  if (volume >= most) {
    return;
  }
  const auto factor = static_cast<std::int32_t>(volume);
  const auto full = static_cast<std::int32_t>(most);
  for (std::int16_t &sample : samples) {
    sample = static_cast<std::int16_t>(sample * factor / full);
  }
}

}  // namespace prvsly
