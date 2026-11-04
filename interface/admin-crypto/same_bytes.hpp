/**
 * @file same_bytes.hpp
 * @brief Two secrets compared in time that does not tell where they differ.
 *
 * The password's hash and a session's identifier are compared this way, so a
 * client on the network cannot learn a secret byte by byte from how long an
 * answer takes. Pure, so `same_bytes_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_CRYPTO_SAME_BYTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_CRYPTO_SAME_BYTES_HPP_

#include <cstdint>
#include <span>

namespace prvsly::crypto {

/**
 * @brief Whether two byte strings are the same.
 * @param one Any bytes, also none.
 * @param other Any bytes, also none.
 * @return `true` if both have the same length and the same bytes. The time it
 *         takes depends on the lengths only; for strings of one length it does
 *         not depend on where they differ.
 */
[[nodiscard]] bool SameBytes(std::span<const std::uint8_t> one, std::span<const std::uint8_t> other);

}  // namespace prvsly::crypto

#endif  // PRVSLY_INTERFACE_ADMIN_CRYPTO_SAME_BYTES_HPP_
