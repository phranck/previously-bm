//
// sound_latency_test.cpp
//
// Tests the latency the Pi's sound keeps for the one the emulator asks for
// (boards/raspberry-pi/sound/sound_latency.hpp): both boards keep the longest
// latency the `audio_buffer_ms` setting takes, whole; the latency kept is the
// one asked for at the output's rate, at least two of the board's transfers
// and at most what its queue holds; a USB device's transfer counts as twice
// the one Circle's driver starts it with; and the emulator's pacing
// (emulator/previous/sound/sound_pacing.hpp) keeps a whole transfer queued
// with the fewest kept. The latency opened with a USB sound device holds two
// of HDMI's transfers where the sound can switch to HDMI, and a sound with
// nothing playing leaves the pacing as it is with an output.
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

#include <limits>

namespace {

using prvsly::KeptLatencyFrames;
using prvsly::kPi4SoundQueue;
using prvsly::kPi5SoundQueue;
using prvsly::UsbSoundQueue;
using prvsly::test::Check;

constexpr const char *kName = "pi sound latency";
constexpr unsigned kMillisecondsPerSecond = 1000;  ///< The milliseconds a second has.
constexpr unsigned kStereo16FrameBytes = 4;        ///< A frame of signed 16-bit stereo: `4` bytes.
/// One millisecond at 48 kHz in signed 16-bit stereo: `192` bytes, 48 frames.
constexpr unsigned kUsbMillisecondBytes = prvsly::kPiSoundRate / kMillisecondsPerSecond * kStereo16FrameBytes;
/// A piece of the NeXT's sound that `TestSilence()` plays: `10` ms, 441
/// frames at 44.1 kHz and 480 at 48 kHz, whole at both.
constexpr unsigned kPieceMilliseconds = 10;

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

void TestUsbQueue() {
  // One millisecond at 48 kHz, signed 16-bit stereo: a full-speed device's
  // transfer, 48 frames of 4 bytes.
  const prvsly::SoundQueue usb = UsbSoundQueue(kUsbMillisecondBytes, kStereo16FrameBytes);
  Check(usb.transfer_frames == 96 && usb.frames == 24000, kName,
        "a USB device's transfer counts as twice the one it starts with, and its queue holds 500 ms");
  Check(UsbSoundQueue(kUsbMillisecondBytes - 2, kStereo16FrameBytes).transfer_frames == 96, kName,
        "a part of a frame counts as a whole one");
  Check(UsbSoundQueue(288, 6).transfer_frames == 96, kName, "24-bit stereo, 6 bytes a frame, counts the same frames");
  Check(UsbSoundQueue(std::numeric_limits<unsigned>::max(), 1).transfer_frames == 24000, kName,
        "a transfer counts as no more than the queue holds");
  Check(UsbSoundQueue(kUsbMillisecondBytes, 0).transfer_frames == 0, kName, "a frame of no bytes gives no transfer");
  Check(KeptLatencyFrames(Asked(PRVSLY_SETTING_AUDIO_BUFFER_MS_MIN), usb) == 960 && KeptLatencyFrames(0, usb) == 192,
        kName, "USB keeps the setting's shortest, 20 ms, and two of its transfers at least");
}

void TestPacing() {
  // The fewest transfers kept rest on how the emulator paces its sound: it
  // fills the output to half the latency kept, and that half has to be a
  // whole transfer, or the DMA takes one with silence in it.
  for (const prvsly::SoundQueue &queue :
       {kPi4SoundQueue, kPi5SoundQueue, UsbSoundQueue(kUsbMillisecondBytes, kStereo16FrameBytes)}) {
    const unsigned kept = KeptLatencyFrames(Asked(PRVSLY_SETTING_AUDIO_BUFFER_MS_MIN), queue);
    prvsly::SoundPacing pacing;
    pacing.Open({.rate = prvsly::kPiSoundRate, .latency = kept});
    Check(pacing.SilenceFrames({.free = kept}) >= queue.transfer_frames, kName,
          "silence fills an empty output to a whole transfer at least");
    Check(pacing.QueuedBytes({.free = kept - queue.transfer_frames}) == 0, kName,
          "and the NeXT sends until the output holds more than a whole transfer");
  }
}

void TestLatencyQueue() {
  const unsigned shortest = Asked(PRVSLY_SETTING_AUDIO_BUFFER_MS_MIN);
  const prvsly::SoundQueue usb = UsbSoundQueue(kUsbMillisecondBytes, kStereo16FrameBytes);
  Check(KeptLatencyFrames(shortest, prvsly::LatencyQueue(kPi5SoundQueue, nullptr, false)) == 3072, kName,
        "without an output playing, the latency keeps two of the board's transfers");
  Check(KeptLatencyFrames(shortest, prvsly::LatencyQueue(kPi5SoundQueue, &usb, true)) == 3072, kName,
        "a USB sound device that can give the sound back to HDMI keeps two of HDMI's transfers too");
  Check(KeptLatencyFrames(shortest, prvsly::LatencyQueue(kPi5SoundQueue, &usb, false)) == 960, kName,
        "a USB sound device alone keeps the setting's shortest, 20 ms");
  const prvsly::SoundQueue wide = UsbSoundQueue(kUsbMillisecondBytes * 8, kStereo16FrameBytes);
  Check(prvsly::LatencyQueue(kPi4SoundQueue, &wide, true).transfer_frames == wide.transfer_frames, kName,
        "a USB transfer wider than the board's counts as the wider");
}

void TestSilence() {
  // Without an output playing, the sound reports itself half full, where
  // the emulator's pacing neither holds the NeXT back, stretches its sound,
  // nor feeds silence, so the emulator runs as it does with an output.
  for (const prvsly::SoundQueue &queue :
       {kPi4SoundQueue, kPi5SoundQueue, UsbSoundQueue(kUsbMillisecondBytes, kStereo16FrameBytes)}) {
    for (const int milliseconds : {PRVSLY_SETTING_AUDIO_BUFFER_MS_MIN, PRVSLY_SETTING_AUDIO_BUFFER_MS_DEFAULT,
                                   PRVSLY_SETTING_AUDIO_BUFFER_MS_MAX}) {
      const unsigned kept = KeptLatencyFrames(Asked(static_cast<unsigned>(milliseconds)), queue);
      const prvsly::OutputRoom room{.free = prvsly::SilentFreeFrames(kept)};
      prvsly::SoundPacing pacing;
      pacing.Open({.rate = prvsly::kPiSoundRate, .latency = kept});
      Check(pacing.QueuedBytes(room) == 0 && pacing.SilenceFrames(room) == 0, kName,
            "with nothing playing, the NeXT sends its sound and no silence is fed");
      // A stretched piece has at least one frame more than the piece at
      // 48 kHz; the pacing's rounding may leave one fewer.
      Check(pacing.Frames(PRVSLY_SOUND_LATENCY_RATE / kMillisecondsPerSecond * kPieceMilliseconds, room) <=
                prvsly::kPiSoundRate / kMillisecondsPerSecond * kPieceMilliseconds,
            kName, "and its sound is converted to 48 kHz without stretching");
    }
  }
  Check(prvsly::SilentFreeFrames(0) == 0, kName, "without a latency, nothing is free");
}

}  // namespace

int main() {
  TestLongest();
  TestAsked();
  TestShortest();
  TestQueue();
  TestQueueFrames();
  TestUsbQueue();
  TestPacing();
  TestLatencyQueue();
  TestSilence();
  return prvsly::test::Finish();
}
