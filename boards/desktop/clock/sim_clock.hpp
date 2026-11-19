/**
 * @file sim_clock.hpp
 * @brief The desktop simulator's clock: virtual time that moves only when
 *        the emulator waits, or the host's own time in the live mode.
 *
 * A scripted test runs as fast as the host allows and still takes the same
 * course every time: the emulator's waits and its display refreshes move
 * the time on, nothing else does, and a script counts its frames by the
 * refreshes of a display of the rate given. The live mode, which shows the
 * NeXT in a browser, runs on the host's own time instead.
 *
 * Only the emulator's thread uses it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_DESKTOP_CLOCK_SIM_CLOCK_HPP_
#define PRVSLY_BOARDS_DESKTOP_CLOCK_SIM_CLOCK_HPP_

#include <chrono>

namespace prvsly::desktop {

/**
 * @brief Virtual time, or the host's, and a display's refreshes on it.
 *
 * The simulator holds one (`Simulator::Clock()` in
 * `boards/desktop/simulator/simulator.hpp`); `prvsly_time()` reads it, and
 * `prvsly_sleep_us()` and `prvsly_picture_show()` move it on
 * (`boards/desktop/simulator/host_entry.cpp`).
 */
class SimClock {
public:
  /// The display's refresh rate unless one is given: `60` Hz. The
  /// constructor takes it by default, and `SimulatorOptions::refresh_rate`
  /// starts at it, which `PRVSLY_SIM_REFRESH` replaces
  /// (`boards/desktop/simulator/previously_sim.cpp`). At it, `WaitForRefresh()` waits
  /// to the next sixtieth of a second, so a script's frame
  /// (`ScriptLine::frame`) is a sixtieth of a second of virtual time.
  static constexpr double kDefaultRefreshRate = 60.0;
  /// How far the virtual time moves when a picture is shown without waiting
  /// for a refresh: `1e-4` s, 0.1 ms. `Show()` adds it, for each of the
  /// NeXT's frames the front end shows with `prvsly_picture_show(0)`
  /// (`Simulator::Show`); at `60` Hz about 167 of them make a refresh. A
  /// larger value moves a script's frames on faster for the same frames of
  /// the NeXT. The live mode ignores it.
  static constexpr double kShowSeconds = 1e-4;

  /**
   * @brief Starts at `0`, in virtual time.
   * @param refresh_rate The display's refresh rate, in Hz, more than `0`;
   *        `kDefaultRefreshRate` by default. The simulator passes
   *        `SimulatorOptions::refresh_rate`. `WaitForRefresh()` and
   *        `Refreshes()` divide the time by it.
   */
  explicit SimClock(double refresh_rate = kDefaultRefreshRate);

  /**
   * @brief Runs on the host's own time from now on, for the live mode, and
   *        starts it at `0` again.
   *
   * The simulator calls it as it starts with `PRVSLY_SIM_LIVE` set
   * (`Simulator::Simulator`). From then on `Sleep()` and `WaitForRefresh()`
   * sleep the host's thread, `Show()` does nothing, and `Now()` reads the
   * host's clock. There is no way back to virtual time.
   */
  void UseRealTime();

  /**
   * @brief Whether it runs on the host's own time.
   * @return `true` in the live mode, after `UseRealTime()`; `false`, the
   *         start, in virtual time. With `true` the simulator polls the live
   *         page instead of running a script (`Simulator::Tick`), counts a
   *         frame per picture shown, and mixes the sound for the live page.
   */
  [[nodiscard]] bool RealTime() const { return m_bRealTime; }

  /**
   * @brief The time since the start.
   * @return Seconds, from `0` up, never going back: the virtual time, or in
   *         the live mode the host's since `UseRealTime()`.
   */
  [[nodiscard]] double Now();

  /**
   * @brief Waits: moves the virtual time on, or sleeps on the host's.
   * @param seconds How long, from `0` up. The simulator passes the
   *        emulator's microseconds over a million (`Simulator::Sleep`), up to
   *        the largest `unsigned` of them, about 4295 s.
   */
  void Sleep(double seconds);

  /**
   * @brief Waits for the display's next refresh: moves the virtual time to
   *        it, or sleeps on the host's until it.
   *
   * The next refresh is the first whole period of `RefreshRate()` after
   * now; a time within `kRounding` of a refresh counts as that refresh's.
   */
  void WaitForRefresh();

  /**
   * @brief A picture shown without waiting for a refresh: the virtual time
   *        moves on by `kShowSeconds`, and in the live mode nothing happens.
   */
  void Show();

  /**
   * @brief The display's refreshes since the start, in virtual time.
   * @return Their number, from `0` up: the time over a period of
   *         `RefreshRate()`, rounded down, with a time within `kRounding` of
   *         a refresh counted as it. `Simulator::Tick` runs a script's frames
   *         up to it. After `SetRefreshRate()` all the time is counted at the
   *         new rate, so the number jumps.
   */
  [[nodiscard]] long Refreshes() const;

  /**
   * @brief The display's refresh rate.
   * @return Hz, more than `0`: the one given to the constructor, or the last
   *         `SetRefreshRate()`.
   */
  [[nodiscard]] double RefreshRate() const { return m_fRefreshRate; }

  /**
   * @brief Changes the display's refresh rate, as a new video mode does.
   *
   * The simulator calls it once, at frame `30`, with `PRVSLY_SIM_REFRESH_LATER`
   * (`kLaterRefreshFrame` in `boards/desktop/simulator/simulator.cpp`).
   * `Refreshes()` then counts all the time at this rate: a higher one jumps
   * the count ahead, and `Simulator::Tick` runs the frames between at once;
   * a lower one drops it below the frames run, and no frame runs until the
   * count passes them again.
   *
   * @param refresh_rate Hz, more than `0`.
   */
  void SetRefreshRate(double refresh_rate) { m_fRefreshRate = refresh_rate; }

private:
  /**
   * @brief The host's time since the clock started, or since
   *        `UseRealTime()`.
   * @return Seconds, from `0` up, on `std::chrono::steady_clock`.
   */
  [[nodiscard]] double HostSeconds() const;

  /// The time in seconds, from `0` up: the virtual time, or the host's when
  /// last read in the live mode; `0` at the start and after `UseRealTime()`.
  double m_fNow = 0.0;
  /// The display's refresh rate, in Hz, more than `0`; from the
  /// constructor, then from `SetRefreshRate()`.
  double m_fRefreshRate;
  /// Whether it runs on the host's time; `false`, virtual time, at the start,
  /// and `true` from `UseRealTime()` on.
  bool m_bRealTime = false;
  /// When the host's time counts from: when the clock was made, and again at
  /// `UseRealTime()`. Only the live mode reads it.
  std::chrono::steady_clock::time_point m_Start = std::chrono::steady_clock::now();
};

}  // namespace prvsly::desktop

#endif  // PRVSLY_BOARDS_DESKTOP_CLOCK_SIM_CLOCK_HPP_
