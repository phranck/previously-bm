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

/// The frames every output's queue holds: the longest latency
/// `audio_buffer_ms` takes, `PRVSLY_SETTING_AUDIO_BUFFER_MS_MAX`, 500 ms,
/// `24000` frames. `sound_output.cpp` allocates it for each output.
inline constexpr unsigned kPiSoundQueueFrames = SoundQueueFrames(PRVSLY_SETTING_AUDIO_BUFFER_MS_MAX);

/// The Pi 4's queue. Its transfer is 384 frames, 8 ms: Circle's default is
/// ten times that, which would add 80 ms of delay. The queue holds
/// `kPiSoundQueueFrames`, so the Pi 4 keeps 16 ms to 500 ms.
inline constexpr SoundQueue kPi4SoundQueue{
    .transfer_frames = 384,
    .frames = kPiSoundQueueFrames,
};

/// The Pi 5's queue. Its HDMI plays 8 ms transfers slightly slow, at about
/// 47.8 kHz, which roughens the sound, and plays transfers of 1536 frames,
/// 32 ms, at 48 kHz. The queue holds `kPiSoundQueueFrames`, as the Pi 4's
/// does, so the Pi 5 keeps 64 ms to 500 ms.
inline constexpr SoundQueue kPi5SoundQueue{
    .transfer_frames = 1536,
    .frames = kPiSoundQueueFrames,
};

/// How far a USB sound device's transfer can grow past the one Circle's USB
/// audio driver starts it with: `2` times. The driver sizes its two
/// transfer buffers for twice the chunk `CUSBAudioStreamingDevice::Setup()`
/// computes, as an asynchronous device's feedback changes the chunk while
/// it plays (Circle, `lib/sound/usbsoundbasedevice.cpp`, `Start()`). A USB
/// output's transfer counts as that most, so the latency kept holds two of
/// its largest.
inline constexpr unsigned kUsbChunkGrowth = 2;

/**
 * @brief A USB sound device's queue, from the transfer Circle's USB audio
 *        driver starts with.
 *
 * Circle sends a USB output's samples one chunk a transfer, the frames of
 * one of the device's service intervals at the rate
 * (`CUSBAudioStreamingDevice::Setup()` and `UpdateChunkSize()`,
 * `lib/usb/usbaudiostreaming.cpp`), so its size depends on the device and
 * is read from the driver once the output plays.
 *
 * @param chunk_bytes The bytes of that transfer, `GetChunkSizeBytes()`; any.
 * @param frame_bytes The bytes of one of the device's frames: its channels
 *        times the bytes of a sample; `0` gives a transfer of `0` frames.
 * @return `kPiSoundQueueFrames` for the queue, as every output's, and for
 *         the transfer the chunk's frames, a part of a frame counting as a
 *         whole one, times `kUsbChunkGrowth`, but at most the queue.
 */
constexpr SoundQueue UsbSoundQueue(unsigned chunk_bytes, unsigned frame_bytes) {
  if (frame_bytes == 0) {
    return {.transfer_frames = 0, .frames = kPiSoundQueueFrames};
  }
  const std::uint64_t chunk_frames = (std::uint64_t{chunk_bytes} + frame_bytes - 1) / frame_bytes;
  const std::uint64_t most = std::min<std::uint64_t>(chunk_frames * kUsbChunkGrowth, kPiSoundQueueFrames);
  return {.transfer_frames = static_cast<unsigned>(most), .frames = kPiSoundQueueFrames};
}

static_assert(kPi5SoundQueue.frames >= kPi5SoundQueue.transfer_frames * kKeptTransfers,
              "the queue holds the fewest transfers kept");
static_assert(kPiSoundQueueFrames <= kPiSoundRate, "Circle's AllocateQueueFrames() takes at most a second");

/**
 * @brief The latency a Pi keeps for the one the emulator asks for.
 * @param asked_frames The latency asked for, in frames at
 *        `PRVSLY_SOUND_LATENCY_RATE`; any value.
 * @param queue The queue it is kept by, as `LatencyQueue()` chooses it.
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

/**
 * @brief The queue a latency is kept by as the emulator opens the sound.
 *
 * The emulator paces its sound by the latency it reads at that time
 * (`prvsly_sound_latency_frames()`), and the latency stays until it opens
 * the sound again, while the output can switch in between.
 *
 * @param board The board's DMA queue, `kPi4SoundQueue` or `kPi5SoundQueue`,
 *        which HDMI and the headphone jack play from.
 * @param playing The queue of the output playing; `nullptr` without one.
 * @param falls_back `true` where the sound can switch to HDMI or the
 *        headphone jack later, as `audio_out=auto` does once a USB sound
 *        device is removed; `false` where it can't.
 * @return @p board without an output playing, as an output that starts
 *         later is not known yet; with one, its queue, or @p board where
 *         @p falls_back and the board's transfer is the wider, so the
 *         latency holds two transfers of each output it can switch to.
 */
constexpr SoundQueue LatencyQueue(const SoundQueue &board, const SoundQueue *playing, bool falls_back) {
  if (playing == nullptr) {
    return board;
  }
  return falls_back && board.transfer_frames > playing->transfer_frames ? board : *playing;
}

/// What a sound without an output playing reports free of its latency:
/// `1` part in `2`, half of it. Half full is where the emulator's pacing
/// keeps the output (`kHalfPart` in `emulator/previous/sound/sound_pacing.cpp`):
/// the NeXT's sound is not held back, it is not stretched, and no silence is
/// fed, so the emulator runs on as it does with an output.
inline constexpr unsigned kSilentFreeParts = 2;

/**
 * @brief How much a sound without an output playing reports free.
 * @param latency_frames The latency kept, any.
 * @return Half of it, rounded down, `kSilentFreeParts`; what is written is
 *         dropped.
 */
constexpr unsigned SilentFreeFrames(unsigned latency_frames) { return latency_frames / kSilentFreeParts; }

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_SOUND_SOUND_LATENCY_HPP_
