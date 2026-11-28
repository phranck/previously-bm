/**
 * @file clock.hpp
 * @brief The Pi's clock: its time zone, and its time from NTP once the
 *        network is up.
 *
 * The Pi has no clock of its own that keeps running while it is off, so
 * file times and the NeXT's clock come from the network.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_NETWORK_CLOCK_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_NETWORK_CLOCK_HPP_

class CNetSubSystem;

namespace prvsly {

/**
 * @brief Sets the time zone, for Circle's clock and the C library's
 *        `localtime()`; core 0, at start.
 *
 * `StartNetwork()` calls it with the `timezone` setting once a network is
 * chosen, and logs `"Cannot set the time zone"` when it can't; with
 * `network` off it isn't called, and the zone stays UTC. The C library gets
 * it as `TZ` in POSIX's form (`PosixTimeZone()`).
 *
 * @param minutes_east Minutes east of UTC, any: the menu offers `-720` to
 *        `840`, and `0`, the setting's default, is UTC.
 * @return `true` once both have it; `false`, with the zone unchanged, if
 *         it lies `1440` minutes or more from UTC
 *         (`kTimeZoneMinutesLimit`), or the C library refused it.
 */
bool SetTimeZone(int minutes_east);

/**
 * @brief Starts a task that sets the time from NTP once the network is up,
 *        and again every 15 minutes; once, for the one network.
 *
 * A failed attempt is tried again after a pause `ClockPauses` gives
 * (`clock_pauses.hpp`): within seconds, growing up to 5 minutes, until the
 * time was set once, and 5 minutes after that.
 *
 * `StartNetwork()` calls it once the stack is up. The time set is UTC.
 *
 * @param network The network, which lives as long as the Pi runs.
 */
void StartClock(CNetSubSystem *network);

/**
 * @brief Whether the time has come from NTP since the Pi started.
 *
 * The HTTPS client checks a certificate's dates against the time, so it
 * begins no fetch before this (`boards/raspberry-pi/https`).
 *
 * @return `true` once the task `StartClock()` starts has set the time once;
 *         `false` before, which is the start, and without a network.
 */
[[nodiscard]] bool ClockSet();

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_NETWORK_CLOCK_HPP_
