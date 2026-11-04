/**
 * @file sound_latency.hpp
 * @brief The latency the Pi's sound keeps for the one the emulator asks for,
 *        and the queue that holds it.
 *
 * The emulator asks for a latency in frames at `PRVSLY_SOUND_LATENCY_RATE`
 * (`host/sound_output.h`) and keeps the output filled to it. The Pi plays at
 * 48 kHz, and its driver takes the queued frames one DMA transfer at a time.
 * Two things in Circle's `lib/sound/soundbasedevice.cpp` bound what it can
 * keep: `GetChunkInternal()` fills a transfer with silence wherever the queue
 * holds less than one, and `CSoundBaseDevice::Write()` drops what does not
 * fit the queue.
 *
 * Knows nothing of Circle, so `sound_latency_test.cpp` tests it on the host;
 * `sound_output.cpp` keeps the latency it answers.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_SOUND_SOUND_LATENCY_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_SOUND_SOUND_LATENCY_HPP_

#include "core/settings/settings.h"
#include "host/sound_output.h"

#include <algorithm>
#include <cstdint>

namespace prvsly {

/// The rate every output of the Pi 4 and 5 plays at, in Hz: `48000`, HDMI and
/// the Pi 4's headphone jack alike. `Pi4Sound::kSampleRate` is it: both
/// drivers are started at it, `prvsly_sound_open()` returns it, so the
/// emulator converts the NeXT's 44.1 kHz to it, and the mode setter sets
/// HDMI's audio clock for it with each video mode (`HostAv::MatchRate`).
inline constexpr unsigned kPiSoundRate = 48000;

/// The milliseconds a second has: `1000`, for `SoundQueueFrames()`.
inline constexpr unsigned kSoundMillisecondsPerSecond = 1000;

/// How many DMA transfers the latency kept holds at least: 2. The emulator
/// keeps the queue above half its latency (`SoundPacing::QueuedBytes()` and
/// `SoundPacing::SilenceFrames()`, `emulator/previous/sound/sound_pacing.cpp`),
/// so with two transfers of latency a whole transfer is queued whenever the
/// DMA takes one, and no transfer is filled with silence.
inline constexpr unsigned kKeptTransfers = 2;

/** @brief A Pi's sound queue, and the DMA transfers that empty it. */
struct SoundQueue {
  /// The frames one DMA transfer takes from the queue: 384 (8 ms) on the Pi
  /// 4, 1536 (32 ms) on the Pi 5, as `kPi4SoundQueue` and `kPi5SoundQueue`
  /// say why; `0` by default. Circle's drivers count a transfer in samples,
  /// two to a frame, which `sound_output.cpp` hands them
  /// (`kTransferSamples`).
  unsigned transfer_frames = 0;
  /// The frames the queue holds: what `sound_output.cpp` allocates with
  /// `AllocateQueueFrames()`, and the most latency kept; `0` by default.
  unsigned frames = 0;
};

/**
 * @brief The frames a queue at `kPiSoundRate` needs to hold a latency.
 * @param milliseconds The latency, in milliseconds, any.
 * @return Frames at `kPiSoundRate`, `48` a millisecond, rounded down.
 */
constexpr unsigned SoundQueueFrames(unsigned milliseconds) {
  return static_cast<unsigned>(std::uint64_t{kPiSoundRate} * milliseconds / kSoundMillisecondsPerSecond);
}

/// The Pi 4's queue. Its transfer is 384 frames, 8 ms: Circle's default is
/// ten times that, which would add 80 ms of delay. The queue holds the
/// longest latency `audio_buffer_ms` takes, `PRVSLY_SETTING_AUDIO_BUFFER_MS_MAX`,
/// 500 ms, `24000` frames, so the Pi 4 keeps 16 ms to 500 ms.
inline constexpr SoundQueue kPi4SoundQueue{
    .transfer_frames = 384,
    .frames = SoundQueueFrames(PRVSLY_SETTING_AUDIO_BUFFER_MS_MAX),
};

/// The Pi 5's queue. Its HDMI plays 8 ms transfers slightly slow, at about
/// 47.8 kHz, which roughens the sound, and plays transfers of 1536 frames,
/// 32 ms, at 48 kHz. The queue holds the longest latency `audio_buffer_ms`
/// takes, `24000` frames, as the Pi 4's does, so the Pi 5 keeps 64 ms to
/// 500 ms.
inline constexpr SoundQueue kPi5SoundQueue{
    .transfer_frames = 1536,
    .frames = SoundQueueFrames(PRVSLY_SETTING_AUDIO_BUFFER_MS_MAX),
};

static_assert(kPi5SoundQueue.frames >= kPi5SoundQueue.transfer_frames * kKeptTransfers,
              "the queue holds the fewest transfers kept");
static_assert(kPi4SoundQueue.frames <= kPiSoundRate && kPi5SoundQueue.frames <= kPiSoundRate,
              "Circle's AllocateQueueFrames() takes at most a second");

/**
 * @brief The latency a Pi keeps for the one the emulator asks for.
 * @param asked_frames The latency asked for, in frames at
 *        `PRVSLY_SOUND_LATENCY_RATE`; any value.
 * @param queue The board's queue, `kPi4SoundQueue` or `kPi5SoundQueue`.
 * @return Frames at `kPiSoundRate`: the latency asked for at that rate, but
 *         at least `kKeptTransfers` transfers and at most `queue.frames`.
 *         `Pi4Sound::FreeFrames()` fills the queue to it, and the emulator
 *         paces its sound by it through `prvsly_sound_latency_frames()`.
 */
constexpr unsigned KeptLatencyFrames(unsigned asked_frames, const SoundQueue &queue) {
  const std::uint64_t at_rate = std::uint64_t{asked_frames} * kPiSoundRate / PRVSLY_SOUND_LATENCY_RATE;
  const std::uint64_t fewest = std::uint64_t{queue.transfer_frames} * kKeptTransfers;
  return static_cast<unsigned>(std::min<std::uint64_t>(std::max(at_rate, fewest), queue.frames));
}

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_SOUND_SOUND_LATENCY_HPP_
