//
// sound_pace_test.cpp
//
// Tests the desktop simulator's sound output (boards/desktop/sound/
// sound_pace.hpp): the queue holds the latency at the output's rate, plays
// at that rate smoothly or a chunk at a time, runs dry without an underrun
// at the start and with one later, and counts the frames written, those
// with sound and the samples that change.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "boards/desktop/sound/sound_pace.hpp"
#include "core/testing/check.hpp"

#include <cstdint>
#include <vector>

namespace {

using prvsly::desktop::SoundFormat;
using prvsly::desktop::SoundPace;
using prvsly::test::Check;

constexpr const char *kName = "desktop sound";
constexpr unsigned kRate = 48000;     ///< The Pi 4 and 5's HDMI rate.
constexpr unsigned kChunk = 1536;     ///< What the Pi 5's HDMI takes at a time.
constexpr unsigned kLatency = 4410;   ///< 100 ms at 44.1 kHz.

/**
 * @brief Silence, or a sound, of some frames in mono.
 * @param frames How many.
 * @param value Every sample's value.
 * @return The samples.
 */
std::vector<std::int16_t> Samples(unsigned frames, std::int16_t value) { return std::vector<std::int16_t>(frames, value); }

void TestCapacity() {
  SoundPace pace;
  Check(pace.Play(1.0) == 0.0 && pace.FreeFrames() == 0 && pace.Statistics().underruns == 0, kName,
        "closed, it plays nothing and holds nothing");
  pace.Open({.rate = kRate, .chunk = 0, .channels = 1, .latency_frames = kLatency}, 0.0);
  Check(pace.Rate() == kRate && pace.Channels() == 1, kName, "open at the rate and channels given");
  Check(pace.Capacity() == 4800 && pace.FreeFrames() == 4800, kName, "the latency, taken at 44.1 kHz, at the output's rate");
  pace.Write(Samples(1000, 0), 1000);
  Check(pace.FreeFrames() == 3800, kName, "what is written fills it");
}

void TestSmooth() {
  SoundPace pace;
  pace.Open({.rate = kRate, .chunk = 0, .channels = 1, .latency_frames = kLatency}, 0.0);
  pace.Write(Samples(4800, 0), 4800);
  Check(pace.Play(0.05) == 0.0 && pace.FreeFrames() == 2400, kName, "50 ms play 2400 frames");
  Check(pace.Play(0.2) == 0.0 && pace.Statistics().underruns == 0, kName, "running dry at the start isn't an underrun");
}

void TestChunks() {
  SoundPace pace;
  pace.Open({.rate = kRate, .chunk = kChunk, .channels = 1, .latency_frames = kLatency}, 0.0);
  pace.Write(Samples(4800, 0), 4800);
  (void)pace.Play(0.001);
  Check(pace.FreeFrames() == kChunk, kName, "a chunk leaves as soon as it plays");
  (void)pace.Play(0.031);
  Check(pace.FreeFrames() == kChunk, kName, "and the next not before the first has played");
  (void)pace.Play(0.033);
  Check(pace.FreeFrames() == 2 * kChunk, kName, "then the next whole");
}

void TestUnderrun() {
  SoundPace pace;
  pace.Open({.rate = kRate, .chunk = 0, .channels = 1, .latency_frames = kLatency}, 0.0);
  double now = 0.0;
  constexpr double kStepSeconds = 1.0 / 128;  // exact in binary, so the time adds up exactly
  constexpr unsigned kStep = kRate / 128;
  for (int step = 0; step < 3 * 128; ++step) {  // 3 s, kept fed
    now += kStepSeconds;
    (void)pace.Play(now);
    pace.Write(Samples(kStep, 0), kStep);
  }
  Check(pace.Statistics().underruns == 0, kName, "a queue kept fed never runs dry");
  const double missing = pace.Play(now + 0.1);
  Check(pace.Statistics().underruns == 1 && missing > 0.0, kName, "one left to run dry later is an underrun");
}

void TestStatistics() {
  SoundPace pace;
  pace.Open({.rate = kRate, .chunk = 0, .channels = 2, .latency_frames = kLatency}, 0.0);
  pace.Write(Samples(200, 0), 100);
  const std::vector<std::int16_t> tone{0, 5, 0, 5};
  pace.Write(tone, 2);
  const prvsly::desktop::SoundStatistics &statistics = pace.Statistics();
  Check(statistics.written == 102 && statistics.writes == 2, kName, "the frames and writes are counted");
  Check(statistics.sound == 2 && statistics.changing == 2, kName,
        "the frames of writes with sound, and the samples that differ from their write's first");
}

}  // namespace

int main() {
  TestCapacity();
  TestSmooth();
  TestChunks();
  TestUnderrun();
  TestStatistics();
  return prvsly::test::Finish();
}
