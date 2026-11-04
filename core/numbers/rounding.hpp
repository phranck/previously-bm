/**
 * @file rounding.hpp
 * @brief Whole-number division rounded up, and rounding to a multiple.
 *
 * Sizes, line pitches and alignments all need it. None of these adds
 * before it divides, so none wraps where its result fits in the type
 * (SEI CERT INT30-C). Pure computation, so `core/numbers/rounding_test.cpp`
 * tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NUMBERS_ROUNDING_HPP_
#define PRVSLY_CORE_NUMBERS_ROUNDING_HPP_

#include <concepts>
#include <type_traits>

namespace prvsly {

/**
 * @brief Divides and rounds the quotient up.
 *
 * The Pi 5's PHY finds the smallest VCO divider that reaches its VCO's
 * slowest rate by it (`ComputePi5Phy` in
 * `boards/raspberry-pi/display/pi5/phy_settings.cpp`), and its HVS the line
 * buffer and UPM a plane needs (`pi5/list_entry.cpp`).
 *
 * @param value The dividend, any.
 * @param divisor The divisor, `1` or more; `0` is a division by zero.
 * @return The smallest whole number that is at least @p value / @p divisor,
 *         from `0` to @p value.
 */
template <std::unsigned_integral T>
constexpr T DivideRoundingUp(T value, std::type_identity_t<T> divisor) {
  return value / divisor + (value % divisor != 0 ? T{1} : T{0});
}

/**
 * @brief Rounds up to a multiple.
 *
 * The display rounds a frame's pitch up to `16` pixels, so each line starts
 * on a cache line (`Frames` in `boards/raspberry-pi/display/frames.hpp`),
 * the Pi 5 a buffer up to `4096` bytes (`pi5/display_driver.cpp`), and both
 * boards' HVS a line buffer up to its granule (`pi4/list_entry.cpp`,
 * `pi5/list_entry.cpp`).
 *
 * @param value The number to round, any.
 * @param step The multiple to round to, `1` or more; `0` is a division by
 *        zero.
 * @return The smallest multiple of @p step that is at least @p value. The
 *         caller makes sure it fits in the type.
 */
template <std::unsigned_integral T>
constexpr T RoundUpToMultiple(T value, std::type_identity_t<T> step) {
  return DivideRoundingUp(value, step) * step;
}

/**
 * @brief Rounds down to a multiple.
 *
 * The picture's layout rounds the shown width and its left edge down to the
 * HVS's alignment by it (`PlaceView()` in `core/picture/view_layout.cpp`).
 *
 * @param value The number to round, any.
 * @param step The multiple to round to, `1` or more; `0` is a division by
 *        zero.
 * @return The largest multiple of @p step that is at most @p value, from
 *         `0` to @p value.
 */
template <std::unsigned_integral T>
constexpr T RoundDownToMultiple(T value, std::type_identity_t<T> step) {
  return value - value % step;
}

}  // namespace prvsly

#endif  // PRVSLY_CORE_NUMBERS_ROUNDING_HPP_
