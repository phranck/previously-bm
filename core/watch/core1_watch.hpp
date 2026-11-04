/**
 * @file core1_watch.hpp
 * @brief Core 0's watch over the emulator on core 1.
 *
 * Core 1 counts a beat while it makes progress and says what it is doing;
 * core 0 looks now and then and logs where core 1 got stuck if the beat
 * stops for three seconds, and when it moves again. The beat and the
 * stage cross cores, so both are atomic (SEI CERT CON02-C).
 *
 * The watch is pure, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_WATCH_CORE1_WATCH_HPP_
#define PRVSLY_CORE_WATCH_CORE1_WATCH_HPP_

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string_view>

/**
 * @brief What core 1 is doing, as it last said through `Core1Beat::Beat()`.
 *
 * The stage matters only when the beat stops: core 0's warning about a stall
 * (`Kernel::ReportCore1` in `boards/raspberry-pi/kernel/pi_kernel.cpp`) names
 * the last stage by `kCore1StageNames`, so the log shows the work core 1 is
 * stuck in. A `Core1Beat` starts at `Starting`. Each stage from `ReadingKeys`
 * to `WritingSound` is said as core 1 begins that work, and `Emulating` as it
 * returns to the emulator.
 */
enum class Core1Stage : std::uint8_t {
  /// Core 1 has not been launched; the stage a `Core1Beat` starts at. The
  /// beat is still `0` then, and `Core1Watch` reports no stall before the
  /// first beat, so no warning names this stage.
  Starting,
  /// Core 1 is launched and starts Previous (`EmulatorCores::Run` in
  /// `pi_kernel.cpp`). A warning that names it falls in Previous's start,
  /// before core 1 says any other stage.
  StartingEmulator,
  /// Previous runs the emulated NeXT. Core 1 comes back to it after each of
  /// the stages below.
  Emulating,
  /// Core 1 takes the next key change from the keyboards (`prvsly_key_event`
  /// in `boards/raspberry-pi/kernel/host_entry.cpp`).
  ReadingKeys,
  /// Core 1 sets up the frame buffer for the NeXT's picture
  /// (`HostAv::VideoInit` in `boards/raspberry-pi/kernel/host_av_pi4.cpp`).
  SettingUpPicture,
  /// Core 1 places the shown part of the picture on the screen
  /// (`HostAv::SetView`).
  LayingOutPicture,
  /// Core 1 sets the display's mode to the NeXT's frame rate
  /// (`HostAv::MatchRate`).
  SettingVideoMode,
  /// Core 1 lets Circle's tasks, the network and the web UI, run, once a
  /// frame (`HostAv::Present` in `boards/raspberry-pi/kernel/host_av.cpp`).
  RunningTasks,
  /// Core 1 writes the log's waiting lines to the log file, once a frame
  /// (`HostAv::Present`).
  WritingLog,
  /// Core 1 shows a finished frame, after the display's vertical blank where
  /// the frame waits for it (`HostAv::Present`).
  ShowingFrame,
  /// Core 1 hands sound samples to the output (`HostAv::SoundWrite`).
  WritingSound,
  /// Core 1 waits the time Previous asked for (`prvsly_sleep_us` in
  /// `host_entry.cpp`). It beats again on every round of that wait, so a long
  /// sleep is no stall.
  Sleeping,
};

/// How many stages `Core1Stage` has, `12`: `Sleeping`, the last, plus one. It
/// sizes `kCore1StageNames`, so a stage added after `Sleeping` has to become
/// the last one here as well, or its name is missing.
constexpr std::size_t kCore1Stages = static_cast<std::size_t>(Core1Stage::Sleeping) + 1;

/// Each stage as core 0's warning about a stall names it, in `Core1Stage`'s
/// order: `"starting"`, `"starting the emulator"`, `"emulating"`,
/// `"reading keys"`, `"setting up the picture"`, `"laying out the picture"`,
/// `"setting the video mode"`, `"running Circle tasks"`,
/// `"writing the log file"`, `"showing a frame"`, `"writing sound"` and
/// `"sleeping"`.
constexpr std::array<std::string_view, kCore1Stages> kCore1StageNames = {
    "starting",
    "starting the emulator",
    "emulating",
    "reading keys",
    "setting up the picture",
    "laying out the picture",
    "setting the video mode",
    "running Circle tasks",
    "writing the log file",
    "showing a frame",
    "writing sound",
    "sleeping",
};

/**
 * @brief A stage's name, as core 0's warning about a stall shows it.
 * @param stage Any of `Core1Stage`'s stages.
 * @return Its entry in `kCore1StageNames`.
 */
[[nodiscard]] constexpr std::string_view Core1StageName(Core1Stage stage) {
  return kCore1StageNames.at(static_cast<std::size_t>(stage));
}

/**
 * @brief What core 1 says to core 0: a count of beats that grows while core 1
 *        makes progress, and the stage it is in.
 *
 * Core 1 writes it (`Beat()`), core 0 reads it (`Count()`, `Stage()`), so both
 * are atomic (SEI CERT CON02-C). The Pi's kernel holds one (`Kernel`'s
 * `m_Core1Beat` in `boards/raspberry-pi/kernel/pi_kernel.hpp`), which core 0's
 * `Core1Watch` looks at between interrupts.
 */
class Core1Beat {
public:
  /**
   * @brief Core 1: counts a beat and says what it does from now on.
   *
   * Every beat restarts `Core1Watch`'s wait for a stall, and the stage is what
   * the next warning about a stall names.
   *
   * @param stage Any of `Core1Stage`'s stages but `Starting`, which only the
   *              start holds.
   */
  void Beat(Core1Stage stage) {
    m_Stage.store(stage, std::memory_order_relaxed);
    m_nBeat.fetch_add(1, std::memory_order_release);
  }

  /**
   * @brief Core 0: the beats so far.
   * @return Their count: `0` until core 1 is launched and starts the emulator,
   *         then growing by one with each `Beat()`, wrapping around after the
   *         largest `unsigned`. `Core1Watch` compares it with the count it saw
   *         last, so only a change matters.
   */
  [[nodiscard]] unsigned Count() const { return m_nBeat.load(std::memory_order_acquire); }

  /**
   * @brief Core 0: what core 1 said it was doing last.
   * @return The stage of the last `Beat()`, and `Starting` before the first.
   */
  [[nodiscard]] Core1Stage Stage() const { return m_Stage.load(std::memory_order_relaxed); }

private:
  std::atomic<unsigned> m_nBeat{0};                       ///< Beats so far; `0` at the start.
  std::atomic<Core1Stage> m_Stage{Core1Stage::Starting};  ///< The last stage said; `Starting` at the start.
};

/** @brief What changed since core 0 last looked at the beat (`Core1Watch::Look()`). */
struct WatchEvent {
  /// What happened, and what core 0 logs for it (`Kernel::ReportCore1` in
  /// `boards/raspberry-pi/kernel/pi_kernel.cpp`).
  enum class Kind {
    /// Nothing to report: the beat moves, or a stall was reported and goes
    /// on. Core 0 logs nothing.
    None,
    /// The beat has not moved for longer than `Core1Watch::kStall`. Core 0
    /// logs a warning that names the stage core 1 said last; the warning
    /// reaches the serial port at once and the log file once core 1 moves
    /// again. Reported once for each stall.
    Stalled,
    /// The beat moves again after a `Stalled`. Core 0 logs a notice with
    /// `stalled_for`. Reported once for each stall.
    Resumed,
  };
  Kind kind = Kind::None;                  ///< What happened; `None` unless a stall begins or ends.
  /// With `Resumed`, how long the beat had not moved, from its last move
  /// before the stall to its first after it, which is more than
  /// `Core1Watch::kStall`. `0` with `None` and `Stalled`.
  std::chrono::milliseconds stalled_for{};
};

/**
 * @brief Core 0's view of the beat: notices when core 1 stops making
 *        progress and when it starts again.
 */
class Core1Watch {
public:
  /// How long the beat may stand still before it is a stall: 3 s. `Look()`
  /// reports `Stalled` once the beat has not moved for longer than this. The
  /// warning core 0 logs then states this time. A shorter time also warns
  /// about work that only takes long without a beat; a longer one reports a
  /// real stall later.
  static constexpr std::chrono::seconds kStall{3};

  /**
   * @brief Looks at the beat.
   * @param beat `Core1Beat::Count()` now. `0` means core 1 has not started the
   *             emulator, and no stall is reported then.
   * @param now When, on a clock that only goes forward; any duration, which is
   *            taken in milliseconds.
   * @return `Stalled` once when a stall begins, `Resumed` once when it ends,
   *         and `None` at every other look.
   */
  template <typename Duration>
  WatchEvent Look(unsigned beat, Duration now) {
    const auto at = std::chrono::duration_cast<std::chrono::milliseconds>(now);
    if (beat != m_nLastBeat) {
      WatchEvent event;
      if (m_bStalled) {
        event = {.kind = WatchEvent::Kind::Resumed, .stalled_for = at - m_LastChange};
        m_bStalled = false;
      }
      m_nLastBeat = beat;
      m_LastChange = at;
      return event;
    }
    if (beat != 0 && !m_bStalled && at - m_LastChange > kStall) {
      m_bStalled = true;
      return {.kind = WatchEvent::Kind::Stalled};
    }
    return {};
  }

private:
  unsigned m_nLastBeat = 0;                 ///< The beat last seen; `0` at the start.
  std::chrono::milliseconds m_LastChange{}; ///< When the beat last moved; `0` at the start.
  bool m_bStalled = false;                  ///< Whether a stall was reported and has not ended; `false` at the start.
};

#endif  // PRVSLY_CORE_WATCH_CORE1_WATCH_HPP_
