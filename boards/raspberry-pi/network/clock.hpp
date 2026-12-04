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

#include "core/network/time_zone.hpp"

class CNetSubSystem;

namespace prvsly {

/**
 * @brief Sets the time zone, for the C library's `localtime()` and Circle's
 *        clock; core 0, at start.
 *
 * `StartNetwork()` calls it with the `timezone` setting once a network is
 * chosen, and logs `"Cannot set the time zone"` when it can't; with
 * `network` off it isn't called, and the zone stays UTC. The C library gets
 * it as `TZ`, the zone's POSIX rule with its daylight saving
 * (`TimeZoneRule()`). Circle's clock takes a fixed offset, the one of the
 * moment (`FollowTimeZone()`).
 *
 * @param zone The zone (`ReadTimeZone()`).
 * @return `true` once both have it; `false` if the C library refused it or
 *         Circle the offset.
 */
bool SetTimeZone(const TimeZoneSetting &zone);

/**
 * @brief Sets Circle's clock to the offset the C library's zone has now,
 *        which FAT's file times and Circle's log follow.
 *
 * `SetTimeZone()` calls it, and the clock's task each time the time comes
 * from NTP, every 15 minutes, so the offset follows daylight saving that
 * long after it changes.
 *
 * @return `true` once Circle has it; `false` if `localtime()` gave no time,
 *         or Circle refused the offset.
 */
bool FollowTimeZone();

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
