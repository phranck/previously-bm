/**
 * @file random_check.hpp
 * @brief The check that the source of randomness works, made once at start.
 *
 * Session identifiers and salts come from a hardware source. At start the
 * admin draws two blocks from it and asks whether they look like a working
 * source. If they do not, signing in and setting a password are refused,
 * since an identifier anybody can guess is worse than none. Pure, so
 * `random_check_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_ACCESS_RANDOM_CHECK_HPP_
#define PRVSLY_INTERFACE_ADMIN_ACCESS_RANDOM_CHECK_HPP_

#include <cstdint>
#include <span>

namespace prvsly::admin {

/**
 * @brief Whether two draws look like they came from a working source of randomness.
 * @param first The bytes of one draw.
 * @param second The bytes of the next draw, as many.
 * @return `true` if both draws have bytes, are of one size, differ, and neither is all zeros.
 */
[[nodiscard]] bool DrawLooksSound(std::span<const std::uint8_t> first, std::span<const std::uint8_t> second);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_ACCESS_RANDOM_CHECK_HPP_
