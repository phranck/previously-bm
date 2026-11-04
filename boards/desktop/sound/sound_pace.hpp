/**
 * @file sound_pace.hpp
 * @brief The desktop simulator's sound output: a queue that plays at the
 *        output's rate on the simulator's clock, and what was written to it.
 *
 * Nothing is heard: the queue only takes the frames away as an output of
 * the Pi's would, smoothly as the Pi 4's analogue output, or a chunk at a
 * time as the Pi 5's HDMI (the chunk asked for). That is enough to show
 * whether the emulator keeps the output fed and at the right pitch, which
 * the statistics tell a test (`tests/desktop/run.py`, through a script's
 * `audio` line).
 *
 * Only the emulator's thread uses it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_DESKTOP_SOUND_SOUND_PACE_HPP_
#define PRVSLY_BOARDS_DESKTOP_SOUND_SOUND_PACE_HPP_

#include "host/sound_output.h"

#include <cstdint>
#include <span>

namespace prvsly::desktop {

/**
 * @brief What was written to the output, and how full its queue was.
 *
 * A script's `audio` line reports it as one `"audio written "` line
 * (`Simulator::ReportSound` in `boards/desktop/simulator/simulator.cpp`),
 * and `tests/desktop/run.py` reads its `sound` frames. `SoundPace::Open()`
 * starts it again.
 */
struct SoundStatistics {
  /// The frames written since the output opened, from `0` up; `0` at the
  /// start. Past `kUnderrunsAfterSeconds` and `kFillAfterSeconds` of them, at
  /// the output's rate, the underruns and the fill count.
  long written = 0;
  /// The writes since the output opened, from `0` up; `0` at the start.
  long writes = 0;
  /// The times the queue ran dry once a second's frames were written, from
  /// `0` up; `0` at the start. Each is also reported at once as
  /// `"audio underrun ("` with the frames short.
  long underruns = 0;
  /// The samples that differ from their write's first, from `0` up; `0` at
  /// the start. `0` after writes of silence or of one value only.
  long changing = 0;
  /// The frames of the writes with a sample that isn't silence, from `0` up;
  /// `0` at the start. The desktop tests take the difference between two
  /// reports as the sound written between them.
  long sound = 0;
  /// The fewest frames queued before a write once two seconds' frames were
  /// written, from `0` up; `kNoFillYet`, `1e9`, until then.
  double min_fill = 0.0;
  /// The most queued after a write once two seconds' frames were written,
  /// from `0` up; `0` until then.
  double max_fill = 0.0;
};

/**
 * @brief How the output is opened, as `Simulator::OpenSound` fills it from
 *        `SimulatorOptions` and the emulator's call.
 */
struct SoundFormat {
  /// Its rate, in Hz, more than `0`: `PRVSLY_SIM_RATE` from `8000` up, else
  /// `kLatencyRate`, `44100`; `0` by default. `prvsly_sound_open()` returns
  /// it, and the emulator converts the NeXT's sound to it. Every frame count
  /// here is at this rate.
  unsigned rate = 0;
  /// The frames it takes at a time: `PRVSLY_SIM_CHUNK` above `0`, as the Pi
  /// 5's HDMI takes `1536`; `0`, the default, plays smoothly, a frame at a
  /// time as the clock moves.
  unsigned chunk = 0;
  /// `1` for mono, `2` for stereo, as `prvsly_sound_open()` asks; `1` by
  /// default. A write holds this many samples a frame.
  unsigned channels = 1;
  /// The frames to keep queued, at `SoundPace::kLatencyRate`: the
  /// `audio_buffer_ms` setting, `882` to `22050` frames; `0` by default.
  /// `SoundPace::Capacity()` is it at `rate`.
  unsigned latency_frames = 0;
};

/**
 * @brief The output's queue, played on the simulator's clock.
 *
 * The simulator holds one (`Simulator::m_Sound`). Its `PlaySound` plays the
 * queue up to the clock's time before every `FreeFrames()` and `Write()`.
 */
class SoundPace {
public:
  /// The rate the latency the emulator asks for is counted at:
  /// `PRVSLY_SOUND_LATENCY_RATE`, `44100` Hz (`host/sound_output.h`).
  /// `Open()` converts `SoundFormat::latency_frames` from it to the output's
  /// rate, and the simulator's output plays at it unless `PRVSLY_SIM_RATE`
  /// says otherwise (`SimulatorOptions::sound_rate`).
  static constexpr unsigned kLatencyRate = PRVSLY_SOUND_LATENCY_RATE;

  /**
   * @brief Opens the output, with an empty queue, and starts the statistics
   *        again.
   *
   * The emulator opens it as it starts and after a display mode change
   * (`prvsly_sound_open()`).
   *
   * @param format How.
   * @param now The clock's time, in seconds, from which `Play()` counts.
   */
  void Open(const SoundFormat &format, double now);

  /**
   * @brief The frames the queue holds at most: the latency at the output's rate.
   * @return Frames, from `0` up; `0` before `Open()`.
   *         `prvsly_sound_latency_frames()` gives it, so the emulator paces
   *         its sound by it.
   */
  [[nodiscard]] unsigned Capacity() const { return m_nCapacity; }

  /**
   * @brief Plays what the time since the last call takes from the queue.
   *
   * Smoothly, the time's frames at the output's rate leave the queue. With a
   * chunk, a whole chunk leaves each time the one before has played. Does
   * nothing before `Open()`.
   *
   * @param now The clock's time, in seconds, not before the last call's.
   * @return The frames the output found missing, more than `0`, if it ran
   *         dry once a second's frames were written, which counts as an
   *         underrun; `0` otherwise, also when it ran dry before.
   */
  double Play(double now);

  /**
   * @brief The frames that fit without going past the latency; the caller
   *        has played the queue up to now first.
   * @return Frames, from `0` to `Capacity()`: the capacity less what is
   *         queued, `0` once the queue holds that much.
   *         `prvsly_sound_free_frames()` gives it.
   */
  [[nodiscard]] unsigned FreeFrames() const;

  /**
   * @brief Queues samples; the caller has played the queue up to now first.
   *
   * Nothing is kept but their count and the statistics. The queue takes any
   * number of frames, also past `Capacity()`.
   *
   * @param samples The samples, interleaved if stereo; only the first
   *        @p frames times the channels of them count for the statistics.
   * @param frames How many frames, from `0` up.
   */
  void Write(std::span<const std::int16_t> samples, unsigned frames);

  /**
   * @brief What was written, and how full the queue was.
   * @return The statistics since `Open()`.
   */
  [[nodiscard]] const SoundStatistics &Statistics() const { return m_Statistics; }

  /**
   * @brief The output's rate.
   * @return Hz: `SoundFormat::rate` since `Open()`; `0` before.
   */
  [[nodiscard]] unsigned Rate() const { return m_Format.rate; }

  /**
   * @brief The output's channels.
   * @return `1` or `2`, as opened; `1` before `Open()`. The simulator
   *         sizes each write's samples by it, and the live page mixes them
   *         to mono by it.
   */
  [[nodiscard]] unsigned Channels() const { return m_Format.channels; }

private:
  /**
   * @brief Whether the output has played long enough for the statistics
   *        to count: the start's frames don't.
   * @param seconds_written The seconds of sound written that it takes:
   *        `kUnderrunsAfterSeconds` or `kFillAfterSeconds`.
   * @return `true` once more than that many seconds' frames, at the output's
   *         rate, were written; `false` before.
   */
  [[nodiscard]] bool PastStart(unsigned seconds_written) const;

  /// How it is open; the `SoundFormat` defaults at the start, whose rate and
  /// chunk of `0` play nothing, which is all `Play()` does before `Open()`.
  SoundFormat m_Format;
  /// The frames it holds at most, from `0` up; `0` at the start.
  unsigned m_nCapacity = 0;
  /// The frames queued, from `0` up, with a fraction while it plays
  /// smoothly; `0` at the start and after `Open()`.
  double m_fQueued = 0.0;
  /// When it last played, in the clock's seconds; `0` at the start, `now`
  /// after `Open()`.
  double m_fLast = 0.0;
  /// The frames of play until the next chunk leaves, up to a chunk; `0` at
  /// the start and after `Open()`, so the first chunk leaves at the first
  /// `Play()`. Unused without a chunk.
  double m_fChunkDue = 0.0;
  /// What was written since `Open()`.
  SoundStatistics m_Statistics;
};

}  // namespace prvsly::desktop

#endif  // PRVSLY_BOARDS_DESKTOP_SOUND_SOUND_PACE_HPP_
