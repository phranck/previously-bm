/**
 * @file load_average.hpp
 * @brief How busy the board has been: the sum of the cores' busy shares over 1, 5 and 15 minutes, 1.0 being one core fully busy.
 *
 * Four cores that are all fully busy read `4.0`. Each sample, every
 * `kLoadSampleSeconds`, is the sum of the busy shares of the cores since the
 * sample before. Each of the three figures moves towards every new sample with
 * its own time constant, `kLoadOneMinuteSeconds`, `kLoadFiveMinutesSeconds` and
 * `kLoadFifteenMinutesSeconds`. They start at `0` when the board does, and a
 * board that has been busy for a minute reads `0.63` of it on its one-minute
 * figure.
 *
 * It has to be fed all the time, even when nobody asks, because an average is a
 * history: `Update()` is called with the clock and does its work every
 * `kLoadSampleSeconds`. Pure, so `load_average_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_BOARD_LOAD_AVERAGE_HPP_
#define PRVSLY_INTERFACE_ADMIN_BOARD_LOAD_AVERAGE_HPP_

#include "interface/admin-board/board_source.hpp"

#include <array>
#include <cstddef>
#include <optional>

namespace prvsly::admin {

/// How often a sample is taken, in seconds: `5`. The three figures change once in this time.
inline constexpr double kLoadSampleSeconds = 5.0;

/// The time constant of the first figure, in seconds: `60`, a minute.
inline constexpr double kLoadOneMinuteSeconds = 60.0;

/// The time constant of the second figure, in seconds: `300`, five minutes.
inline constexpr double kLoadFiveMinutesSeconds = 300.0;

/// The time constant of the third figure, in seconds: `900`, fifteen minutes.
inline constexpr double kLoadFifteenMinutesSeconds = 900.0;

/// The three load figures and what they are read against.
struct LoadReading {
  double one = 0.0;          ///< The sum of the cores' busy shares over the last minute, from `0` to the number of cores, `1.0` being one core fully busy; `0` by default.
  double five = 0.0;         ///< The same over the last five minutes, in the same range; `0` by default.
  double fifteen = 0.0;      ///< The same over the last fifteen minutes, in the same range; `0` by default.
  std::size_t cores = 0;     ///< How many cores the board has, which the figures mean nothing without: `4.0` is flat out on four cores and four times too much for one; `0` by default.
};

/** @brief The load of the board, kept up to date by `Update()`. */
class LoadAverage {
public:
  /**
   * @brief Takes a sample if one is due.
   * @param now The time in seconds on a clock that only goes forward.
   * @param board The board whose cores are read.
   *
   * The first call that finds cores only remembers them. A board that cannot
   * tell its cores leaves the load as it was and is asked again at the next
   * sample; a board whose count of cores changes starts again from the new
   * count, keeping the averages.
   */
  void Update(double now, const BoardSource &board);

  /**
   * @brief The load.
   * @return The three figures and the core count, or none while no cores have been read.
   */
  [[nodiscard]] std::optional<LoadReading> Reading() const;

private:
  bool m_bStarted = false;                  ///< Whether the cores have been read once; `false` at the start.
  double m_NextAt = 0.0;                    ///< The time from which the next sample is due, in seconds; `0` at the start.
  double m_LastAt = 0.0;                    ///< The time of the last sample, in seconds; `0` at the start.
  std::array<CoreTime, kCoresMax> m_Last{}; ///< The cores at the last sample; all `0` at the start.
  std::size_t m_nCores = 0;                 ///< How many of them there are; `0` at the start.
  double m_One = 0.0;                       ///< The one-minute figure; `0` at the start.
  double m_Five = 0.0;                      ///< The five-minute figure; `0` at the start.
  double m_Fifteen = 0.0;                   ///< The fifteen-minute figure; `0` at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_BOARD_LOAD_AVERAGE_HPP_
