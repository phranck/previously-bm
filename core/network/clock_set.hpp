/**
 * @file clock_set.hpp
 * @brief Whether the host's clock has been set to the real time.
 *
 * The Pi has no clock that keeps time while it is off. Its clock counts from
 * 1970 until NTP sets it (`ClockTask` in `boards/raspberry-pi/network/clock.cpp`),
 * which happens seconds after its network is up, and never on a Pi without
 * one. The NeXT asks Previous's time server for the time
 * (`emulator/previous/network/slirp_calls.cpp`), and is answered only once
 * the clock is set: a clock still on 1970 would put the NeXT's date there,
 * which is worse than the date its disk holds.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NETWORK_CLOCK_SET_HPP_
#define PRVSLY_CORE_NETWORK_CLOCK_SET_HPP_

#include <cstdint>

namespace prvsly {

/// The first moment a clock that was set can show, in seconds since 1970:
/// `1767225600`, 2026-01-01 00:00:00 UTC, before the first Previously ran. A
/// clock that shows an earlier time was never set; one that was set shows a
/// later one for as long as Previously exists.
inline constexpr std::int64_t kFirstSetClockSeconds = 1'767'225'600;

/**
 * @brief Whether a clock shows a time it was set to.
 * @param unix_seconds What the clock shows, in seconds since 1970.
 * @return `true` if it is `kFirstSetClockSeconds` or later; `false`
 *         otherwise, as for a clock that counts from 1970.
 */
[[nodiscard]] constexpr bool ClockIsSet(std::int64_t unix_seconds) { return unix_seconds >= kFirstSetClockSeconds; }

}  // namespace prvsly

#endif  // PRVSLY_CORE_NETWORK_CLOCK_SET_HPP_
