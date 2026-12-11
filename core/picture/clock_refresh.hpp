/**
 * @file clock_refresh.hpp
 * @brief When a display that refreshes on a clock alone refreshes next.
 *
 * A Pi without a display has no vertical blank to wait for, so its picture
 * waits for refreshes on a grid of the clock instead
 * (`Pi4Video::Present()` in `boards/raspberry-pi/picture/video_output.cpp`).
 * The refresh measurement, the Control Board and its messages then keep the pace
 * they have with a display.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PICTURE_CLOCK_REFRESH_HPP_
#define PRVSLY_CORE_PICTURE_CLOCK_REFRESH_HPP_

#include <cstdint>

namespace prvsly {

/// The refreshes a second of a display that refreshes on the clock alone:
/// `60`, the rate the NeXT's display runs at and the emulator asks for.
inline constexpr std::uint64_t kClockRefreshHz = 60;

/**
 * @brief When the next refresh is due, as a display's vertical blank: the
 *        refreshes stand on a grid of @p period from the last one, and a
 *        wait that starts after a refresh was due waits for the next one on
 *        the grid.
 * @param last The last refresh's time, in ticks; `0` before the first.
 * @param now The time now, in the same ticks.
 * @param period The ticks from one refresh to the next, more than `0`.
 * @return The first time on the grid after @p now; @p now plus @p period
 *         before the first refresh, and if @p now lies before @p last.
 */
[[nodiscard]] constexpr std::uint64_t NextClockRefresh(std::uint64_t last, std::uint64_t now, std::uint64_t period) {
  if (last == 0 || now < last) {
    return now + period;
  }
  return last + (((now - last) / period) + 1) * period;
}

}  // namespace prvsly

#endif  // PRVSLY_CORE_PICTURE_CLOCK_REFRESH_HPP_
