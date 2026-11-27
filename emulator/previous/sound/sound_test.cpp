//
// sound_test.cpp
//
// Tests the NeXT's sound kept to the output's pace
// (emulator/previous/sound/sound_pacing.hpp): pieces at the two rates'
// ratio add up to the true length, a dry output gets longer pieces, the
// fill Previous is told and the silence that keeps the output half full,
// frames stretched by interpolation, a step across the whole range among
// them, big endian samples, and the volume; and the test tone made a piece
// at a time (emulator/previous/sound/test_tone.hpp), so the menu goes on
// between its pieces.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "emulator/previous/sound/sound_pacing.hpp"
#include "emulator/previous/sound/test_tone.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace {

using prvsly::kSoundPieceFrames;
using prvsly::kSoundPieceFramesMax;
using prvsly::SoundPacing;
using prvsly::test::Check;

constexpr unsigned kHdmiRate = 48000;        ///< The Pi's HDMI sound's rate.
constexpr unsigned kLatency = 5760;          ///< 120 ms at 48 kHz.
constexpr unsigned kHalfFull = kLatency / 2;  ///< Half of it.
constexpr unsigned kPieces = 100;            ///< The pieces the pitch test plays.
constexpr std::int16_t kLowest = -32768;     ///< The lowest sample.
constexpr std::int16_t kHighest = 32767;     ///< The highest.

void TestPitch() {
  const char *name = "pitch";
  SoundPacing pacing;
  pacing.Open({.rate = kHdmiRate, .latency = kLatency});
  Check(pacing.Rate() == kHdmiRate, name, "the output's rate");
  unsigned total = 0;
  for (unsigned piece = 0; piece < kPieces; ++piece) {
    total += pacing.Frames(kSoundPieceFrames, {.free = kHalfFull});
  }
  const auto expected = static_cast<unsigned>(static_cast<std::uint64_t>(kPieces) * kSoundPieceFrames * kHdmiRate / prvsly::kNextSoundRate);
  Check(total == expected, name, "pieces add up to their true length at 48 kHz, the fractions carried");
  Check(pacing.Frames(1, {.free = kHalfFull}) == 1 && pacing.Frames(0, {.free = kHalfFull}) == 0, name, "a piece of less than two frames stays");
}

void TestDry() {
  const char *name = "dry";
  SoundPacing pacing;
  pacing.Open({.rate = kHdmiRate, .latency = kLatency});
  const unsigned normal = pacing.Frames(kSoundPieceFrames, {.free = kHalfFull});
  const unsigned dry = pacing.Frames(kSoundPieceFrames, {.free = kLatency});
  Check(dry > normal && dry <= kSoundPieceFramesMax, name, "an output almost dry gets a longer piece, to twice and one more");
}

void TestFill() {
  const char *name = "fill";
  SoundPacing pacing;
  pacing.Open({.rate = kHdmiRate, .latency = kLatency});
  Check(pacing.QueuedBytes({.free = kLatency}) == 0 && pacing.QueuedBytes({.free = kHalfFull}) == 0, name,
        "Previous hears of nothing until the output is over half full");
  Check(pacing.QueuedBytes({.free = 2000}) == 13816, name, "then of what it holds, in the NeXT's bytes at 44.1 kHz");
  Check(pacing.SilenceFrames({.free = kLatency}) == kHalfFull && pacing.SilenceFrames({.free = 1000}) == 0, name,
        "silence fills it to half, and no further");
  SoundPacing none;
  none.Open({.rate = 0, .latency = kLatency});
  Check(none.Frames(kSoundPieceFrames, {.free = kLatency}) == kSoundPieceFrames && none.QueuedBytes({.free = 0}) == 0 &&
            none.SilenceFrames({.free = kLatency}) == 0,
        name, "without an output, nothing is paced");
}

void TestResample() {
  const char *name = "resample";
  const std::array<std::int16_t, 4> two{0, 0, 1000, -1000};
  std::array<std::int16_t, 6> three{};
  prvsly::ResampleFrames(two, three);
  Check(three == std::array<std::int16_t, 6>{0, 0, 500, -500, 1000, -1000}, name, "the frame between two is between them");
  const std::array<std::int16_t, 4> range{kLowest, kLowest, kHighest, kHighest};
  std::vector<std::int16_t> many(65537 * 2);
  prvsly::ResampleFrames(range, many);
  Check(many.at(65535 * 2) == 32766 && many.at(65536 * 2) == kHighest, name,
        "a step across the whole range, a fraction near 1 of the way");
  std::array<std::int16_t, 4> empty_out{1, 1, 1, 1};
  prvsly::ResampleFrames({}, empty_out);
  Check(empty_out == std::array<std::int16_t, 4>{}, name, "no frames in, silence out");
}

void TestSamples() {
  const char *name = "samples";
  const std::array<std::uint8_t, 4> bytes{0x12, 0x34, 0xFF, 0xFE};
  std::array<std::int16_t, 2> samples{};
  prvsly::FromBigEndian(bytes, samples);
  Check(samples.at(0) == 0x1234 && samples.at(1) == -2, name, "big endian, signed");
  std::array<std::int16_t, 2> loud{1000, -1000};
  prvsly::ScaleVolume(loud, 50, 100);
  Check(loud == std::array<std::int16_t, 2>{500, -500}, name, "half the volume, half the samples");
  prvsly::ScaleVolume(loud, 100, 100);
  Check(loud == std::array<std::int16_t, 2>{500, -500}, name, "full volume leaves them");
  prvsly::ScaleVolume(loud, 0, 100);
  Check(loud == std::array<std::int16_t, 2>{}, name, "no volume, silence");
}

void TestToneInPieces() {
  const char *name = "tone";
  prvsly::TestTone tone;
  Check(!tone.Playing() && tone.Left() == 0, name, "a tone not started plays nothing");
  tone.Start(kHdmiRate);
  Check(tone.Playing() && tone.Left() == kHdmiRate * prvsly::kToneSeconds, name, "a started tone has its two seconds left");
  std::array<std::int16_t, kSoundPieceFrames * prvsly::kSoundChannels> piece{};
  unsigned total = 0;
  unsigned fills = 0;
  while (tone.Playing()) {
    total += tone.Fill(piece);
    ++fills;
  }
  Check(total == kHdmiRate * prvsly::kToneSeconds && fills == (total + kSoundPieceFrames - 1) / kSoundPieceFrames, name,
        "it comes a piece at a time, each call returns, and the pieces add up to its two seconds");
  Check(tone.Fill(piece) == 0, name, "once played, it fills nothing more");

  prvsly::TestTone whole;
  whole.Start(kHdmiRate);
  std::array<std::int16_t, kSoundPieceFrames * prvsly::kSoundChannels> at_once{};
  static_cast<void>(whole.Fill(at_once));
  prvsly::TestTone halves;
  halves.Start(kHdmiRate);
  std::array<std::int16_t, kSoundPieceFrames * prvsly::kSoundChannels> in_halves{};
  const std::span<std::int16_t> both{in_halves};
  static_cast<void>(halves.Fill(both.first(both.size() / 2)));
  static_cast<void>(halves.Fill(both.subspan(both.size() / 2)));
  Check(in_halves == at_once && at_once.at(2) != 0, name, "a piece goes on from where the last one ended");

  prvsly::TestTone silent;
  silent.Start(0);
  Check(!silent.Playing(), name, "without an output's rate it plays nothing");
}

}  // namespace

int main() {
  TestPitch();
  TestDry();
  TestFill();
  TestResample();
  TestSamples();
  TestToneInPieces();
  return prvsly::test::Finish();
}
