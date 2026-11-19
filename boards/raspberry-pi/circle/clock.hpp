/**
 * @file clock.hpp
 * @brief Circle's system clock as a `std::chrono` duration.
 *
 * The clock counts `CLOCKHZ` ticks a second from boot in 64 bits, converted
 * from the CPU's counter without a product that could leave 64 bits, so it
 * neither wraps nor needs converting by hand: durations of it compare and
 * convert with other `std::chrono` durations exactly.
 *
 * Source: Circle, `include/circle/timer.h` (`CLOCKHZ`,
 * `CTimer::GetClockTicks64()`, which converts the counter with
 * `CTimer::CounterToClockTicks()`; `tests/circle/timer_counter_wrap_test.cpp`
 * and `tests/circle/timer_clock_ticks_test.cpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_CLOCK_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_CLOCK_HPP_

#include <circle/timer.h>

#include <chrono>
#include <cstdint>
#include <ratio>

/// A time on the system clock: its ticks since boot, `CLOCKHZ` of them a
/// second, which Circle defines as `1000000`, so a tick is a microsecond.
/// `prvsly_time()` gives the emulator the clock in seconds
/// (`boards/raspberry-pi/kernel/host_entry.cpp`), `prvsly_sleep_us()` waits
/// on it, `HostAv` sums the time spent showing a frame in it
/// (`boards/raspberry-pi/kernel/host_av.hpp`), the log file is synced by it
/// (`LogDevice` in `boards/raspberry-pi/log/log_device.hpp`), core 0 watches
/// core 1 on it (`boards/raspberry-pi/kernel/pi_kernel.cpp`), and the mDNS
/// responder counts its milliseconds from it
/// (`boards/raspberry-pi/network/responder.cpp`).
using ClockTicks = std::chrono::duration<std::uint64_t, std::ratio<1, CLOCKHZ>>;

/// Hertz in a megahertz: `1000000`, for clock rates in megahertz. The
/// kernel logs the CPU's clock and its range in it as it starts
/// (`boards/raspberry-pi/kernel/pi_kernel.cpp`), and `prvsly_cpu_status()`
/// gives the front end the CPU's clock in it, which the front end logs every
/// 10 s (`boards/raspberry-pi/kernel/host_entry.cpp`).
constexpr unsigned kHzPerMHz = 1000000;

/**
 * @brief The system clock now.
 * @return The ticks since boot, from `0` up, never going back.
 */
inline ClockTicks ClockNow() { return ClockTicks{CTimer::GetClockTicks64()}; }

/**
 * @brief The system clock now, as the plain count of its ticks.
 * @return The ticks since boot, from `0` up, never going back; the unit the cores' meters keep (`core/idle/core_meters.hpp`).
 */
inline std::uint64_t ClockNowCount() { return ClockNow().count(); }

/**
 * @brief A duration in seconds.
 * @param duration The duration, any `std::chrono` duration, such as
 *        `ClockTicks`.
 * @return It in seconds, with a fraction.
 */
template <typename Rep, typename Period>
constexpr double Seconds(std::chrono::duration<Rep, Period> duration) {
  return std::chrono::duration<double>(duration).count();
}

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_CLOCK_HPP_
