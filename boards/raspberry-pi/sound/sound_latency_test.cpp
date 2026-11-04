//
// sound_latency_test.cpp
//
// Tests the latency the Pi's sound keeps for the one the emulator asks for
// (boards/raspberry-pi/sound/sound_latency.hpp): both boards keep the longest
// latency the `audio_buffer_ms` setting takes, whole; the latency kept is the
// one asked for at the output's rate, at least two of the board's transfers
// and at most what its queue holds; and the emulator's pacing
// (emulator/previous/sound/sound_pacing.hpp) keeps a whole transfer queued
// with the fewest kept.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "boards/raspberry-pi/sound/sound_latency.hpp"
#include "core/settings/settings.h"
#include "core/testing/check.hpp"
#include "emulator/previous/sound/sound_pacing.hpp"
#include "host/sound_output.h"

namespace {

using prvsly::KeptLatencyFrames;
using prvsly::kPi4SoundQueue;
using prvsly::kPi5SoundQueue;
using prvsly::test::Check;

constexpr const char *kName = "pi sound latency";
constexpr unsigned kMillisecondsPerSecond = 1000;  ///< The milliseconds a second has.

/**
 * @brief A latency as the emulator asks for it (`host/sound_output.h`).
 * @param milliseconds The latency, in milliseconds.
 * @return Frames at `PRVSLY_SOUND_LATENCY_RATE`.
 */
constexpr unsigned Asked(unsigned milliseconds) {
  return PRVSLY_SOUND_LATENCY_RATE * milliseconds / kMillisecondsPerSecond;
}

void TestLongest() {
  const unsigned longest = Asked(PRVSLY_SETTING_AUDIO_BUFFER_MS_MAX);
  Check(KeptLatencyFrames(longest, kPi4SoundQueue) == 24000, kName, "the Pi 4 keeps the setting's longest, 500 ms, whole");
  Check(KeptLatencyFrames(longest, kPi5SoundQueue) == 24000, kName, "the Pi 5 keeps the setting's longest, 500 ms, whole");
}

void TestAsked() {
  const unsigned standard = Asked(PRVSLY_SETTING_AUDIO_BUFFER_MS_DEFAULT);
  Check(KeptLatencyFrames(standard, kPi4SoundQueue) == 5760 && KeptLatencyFrames(standard, kPi5SoundQueue) == 5760, kName,
        "the default, 120 ms, is kept at 48 kHz");
}

void TestShortest() {
  const unsigned shortest = Asked(PRVSLY_SETTING_AUDIO_BUFFER_MS_MIN);
  Check(KeptLatencyFrames(shortest, kPi4SoundQueue) == 960, kName,
        "the Pi 4 keeps the setting's shortest, 20 ms, which is more than two of its 8 ms transfers");
  Check(KeptLatencyFrames(shortest, kPi5SoundQueue) == 3072, kName,
        "the Pi 5 keeps two of its 32 ms transfers rather than the setting's shortest, 20 ms");
}

void TestQueue() {
  const unsigned beyond = Asked(PRVSLY_SETTING_AUDIO_BUFFER_MS_MAX) * 2;
  Check(KeptLatencyFrames(beyond, kPi4SoundQueue) == kPi4SoundQueue.frames &&
            KeptLatencyFrames(beyond, kPi5SoundQueue) == kPi5SoundQueue.frames,
        kName, "no more than the queue holds");
}

void TestQueueFrames() {
  Check(prvsly::SoundQueueFrames(PRVSLY_SETTING_AUDIO_BUFFER_MS_MAX) == 24000 && prvsly::SoundQueueFrames(32) == 1536,
        kName, "a queue holds a latency's milliseconds at 48 kHz");
}

void TestPacing() {
  // The fewest transfers kept rest on how the emulator paces its sound: it
  // fills the output to half the latency kept, and that half has to be a
  // whole transfer, or the DMA takes one with silence in it.
  for (const prvsly::SoundQueue &queue : {kPi4SoundQueue, kPi5SoundQueue}) {
    const unsigned kept = KeptLatencyFrames(Asked(PRVSLY_SETTING_AUDIO_BUFFER_MS_MIN), queue);
    prvsly::SoundPacing pacing;
    pacing.Open({.rate = prvsly::kPiSoundRate, .latency = kept});
    Check(pacing.SilenceFrames({.free = kept}) >= queue.transfer_frames, kName,
          "silence fills an empty output to a whole transfer at least");
    Check(pacing.QueuedBytes({.free = kept - queue.transfer_frames}) == 0, kName,
          "and the NeXT sends until the output holds more than a whole transfer");
  }
}

}  // namespace

int main() {
  TestLongest();
  TestAsked();
  TestShortest();
  TestQueue();
  TestQueueFrames();
  TestPacing();
  return prvsly::test::Finish();
}
