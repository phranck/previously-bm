/**
 * @file sound_pacing.hpp
 * @brief The NeXT's sound, kept to the output's pace: how long each piece
 *        becomes at the output's rate, how full the output tells Previous
 *        it is, and the conversions on the way.
 *
 * The NeXT plays 16-bit big endian stereo at 44.1 kHz (Previous's `snd.c`),
 * and its sound DMA sends faster than it plays: it waits while the output
 * says it has enough. So a piece is converted at exactly the two rates'
 * ratio, its pitch true, and only when the output has almost run dry (a Pi
 * too slow for the machine) is it stretched, to up to twice its length,
 * lower in pitch, rather than leaving gaps.
 *
 * Knows nothing of Previous or the machine, so `sound_test.cpp` tests it on
 * the host; `sound_calls.cpp` drives it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_SOUND_SOUND_PACING_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_SOUND_SOUND_PACING_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly {

/// The NeXT's sample rate: `44100` Hz. The emulator opens the output with it
/// (`prvsly_sound_open` in `host/sound_output.h`), `Frames()` converts from
/// it, `QueuedBytes()` counts in its frames, and the test tone's NeXT way is
/// made at it (`sound_calls.cpp`).
inline constexpr unsigned kNextSoundRate = 44100;
/// Its channels: `2`, stereo, interleaved, left first. The output is opened
/// with it, and every buffer here holds this many samples a frame.
inline constexpr std::size_t kSoundChannels = 2;
/// The bytes of one of the NeXT's frames: `4`, two 16-bit samples.
/// `Audio_Output_Queue_Put()` drops a part frame at the end of a piece, and
/// `QueuedBytes()` counts in it.
inline constexpr std::size_t kNextFrameBytes = 4;
/// The frames of the NeXT's sound taken at a time: `512`, about 11.6 ms.
/// `Audio_Output_Queue_Put()` and the test tone (`sound_calls.cpp`) cut
/// their sound into pieces of at most this.
inline constexpr std::size_t kSoundPieceFrames = 512;
/// The most frames a piece becomes at the output: `2049`, stretched to twice
/// its length at a rate up to twice the NeXT's, and one more. `Frames()`
/// gives no more, and it sizes the buffer the stretched piece goes into
/// (`NextSound::stretched` in `sound_calls.cpp`).
inline constexpr std::size_t kSoundPieceFramesMax = (kSoundPieceFrames * 4) + 1;

/** @brief A sound output. */
struct SoundOutput {
  /// Its sample rate, in Hz: `48000` on the Pi, and in the desktop
  /// simulator what `prvsly_sound_open()` returns there; `0`, the default,
  /// for no output, with which nothing is paced or played.
  unsigned rate = 0;
  /// The frames it keeps queued, at its rate, as
  /// `prvsly_sound_latency_frames()` says; `0` by default. `Frames()`,
  /// `QueuedBytes()` and `SilenceFrames()` measure the output's fill
  /// against it.
  unsigned latency = 0;
};

/** @brief How much the output has room for now. */
struct OutputRoom {
  /// Frames, at the output's rate, from `0` up, as
  /// `prvsly_sound_free_frames()` gives them; `0` by default, a full
  /// output.
  unsigned free = 0;
};

/** @brief The output's rate and latency, and what pieces become there. */
class SoundPacing {
public:
  /**
   * @brief Starts over with an output.
   * @param output The output; its rate `0` for none.
   */
  void Open(SoundOutput output);

  /**
   * @brief The output's sample rate.
   * @return The rate; `0` for no output, with which the emulator plays
   *         neither the NeXT's sound nor the test tone.
   */
  [[nodiscard]] unsigned Rate() const { return m_nRate; }

  /**
   * @brief How many frames a piece of the NeXT's sound becomes at the
   *        output: its frames at the two rates' ratio, the fraction left
   *        over carried to the next piece, or more while the output has
   *        almost run dry.
   *
   * The output has almost run dry while it holds less than an eighth of its
   * latency (`kDryPart` in `sound_pacing.cpp`). The piece then becomes its
   * frames at the ratio, plus one, plus that much again times how far below
   * the eighth the output is: up to twice and one at an empty output. The
   * carried fraction starts again from `0` then.
   *
   * @param frames The piece's frames, at most `kSoundPieceFrames`.
   * @param room The output's room now.
   * @return The frames, at most `kSoundPieceFramesMax`; a piece of fewer
   *         than two frames stays as it is, and so does every piece without
   *         an output.
   */
  unsigned Frames(unsigned frames, OutputRoom room);

  /**
   * @brief What the output holds, as Previous's `Audio_Output_Queue_Size()`
   *        tells it: nothing until it is over half full, so the NeXT sends.
   *
   * The test tone's NeXT way waits too while this is not `0`
   * (`prvsly_next_sound_test_tone` in `sound_calls.cpp`).
   *
   * @param room The output's room now.
   * @return The NeXT's bytes it holds, its frames at the output's rate
   *         counted at `kNextSoundRate`, `kNextFrameBytes` a frame; `0`
   *         while it holds half its latency or less, and without an output.
   */
  [[nodiscard]] int QueuedBytes(OutputRoom room) const;

  /**
   * @brief The frames of silence that keep the output half full while the
   *        NeXT sends nothing.
   * @param room The output's room now.
   * @return The frames from what it holds up to half its latency; `0` while
   *         it holds that much or more, and without an output.
   */
  [[nodiscard]] unsigned SilenceFrames(OutputRoom room) const;

private:
  /**
   * @brief The frames the output holds.
   * @param room Its room now.
   * @return The latency less the room, from `0` up to the latency; `0` when
   *         the room is the latency or more.
   */
  [[nodiscard]] unsigned Held(OutputRoom room) const;

  /// The output's sample rate, from `Open()`; `0` for none, and at the
  /// start.
  unsigned m_nRate = 0;
  /// The frames it keeps queued, from `Open()`; `0` at the start.
  unsigned m_nLatency = 0;
  /// The fraction of a frame left over, from `0` up to below `1`; `0` at the
  /// start, after `Open()` and while the output has almost run dry.
  double m_fCarry = 0.0;
};

/**
 * @brief Stretches or squeezes stereo frames to another number of them, by
 *        linear interpolation.
 *
 * The first frame out is the first in and the last out the last in, and
 * those between are drawn from the two frames in around them.
 *
 * @param in The frames, interleaved; none fills @p out with silence.
 * @param out Where the new ones go, interleaved; its size decides how many.
 */
void ResampleFrames(std::span<const std::int16_t> in, std::span<std::int16_t> out);

/**
 * @brief Turns the NeXT's big endian samples into native ones.
 * @param bytes The NeXT's bytes, two a sample, the high one first.
 * @param samples Where the samples go, half as many as the bytes, each from
 *        `-32768` to `32767`.
 */
void FromBigEndian(std::span<const std::uint8_t> bytes, std::span<std::int16_t> samples);

/**
 * @brief Turns samples down to a volume.
 *
 * Each sample becomes itself times @p volume over @p most, rounded towards
 * `0`. The emulator passes the `volume` setting and
 * `PRVSLY_SETTING_VOLUME_MAX`, `100` (`Write` in `sound_calls.cpp`).
 *
 * @param samples The samples.
 * @param volume `0` (silent) to the most (as they are); more is the most.
 * @param most The volume that leaves them as they are, above `0`.
 */
void ScaleVolume(std::span<std::int16_t> samples, unsigned volume, unsigned most);

}  // namespace prvsly

#endif  // PRVSLY_EMULATOR_PREVIOUS_SOUND_SOUND_PACING_HPP_
