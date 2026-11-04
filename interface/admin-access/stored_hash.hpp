/**
 * @file stored_hash.hpp
 * @brief The line the admin's password is kept in.
 *
 * `scrypt$16384$8$1$<salt as hex>$<hash as hex>`: the same line the Python
 * service writes, so a card or a file made by either is read by both. The cost
 * in the line must be the cost this build uses; a line with another one is not
 * a stored hash, because the memory a check needs is the cost, and a card
 * must not be able to ask for any amount of it. Pure, so
 * `stored_hash_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_ACCESS_STORED_HASH_HPP_
#define PRVSLY_INTERFACE_ADMIN_ACCESS_STORED_HASH_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// The bytes of a password's salt: `16`.
inline constexpr std::size_t kSaltBytes = 16;

/// The bytes of a password's hash: `32`.
inline constexpr std::size_t kHashBytes = 32;

/// The most bytes of a password line the admin reads: `256`. A line past it is no stored hash.
inline constexpr std::size_t kPasswordLineBytesMax = 256;

/** @brief What a password is kept as: a salt and the hash of the password made with it. */
struct StoredHash {
  std::array<std::uint8_t, kSaltBytes> salt{};  ///< The salt; all `0` by default.
  std::array<std::uint8_t, kHashBytes> hash{};  ///< The scrypt hash; all `0` by default.
};

/**
 * @brief Reads a stored hash from a line.
 * @param line The line, with blanks or a line end around it allowed.
 * @return The salt and hash, or `std::nullopt` unless the line is exactly
 *         `scrypt`, the cost this build uses, a salt of `kSaltBytes` and a hash
 *         of `kHashBytes` as lower-case hex, in six fields divided by `$`.
 */
[[nodiscard]] std::optional<StoredHash> ParseStoredHash(std::string_view line);

/**
 * @brief Writes a stored hash as a line, without a line end.
 * @param stored The salt and the hash.
 * @param out Where the line goes.
 * @return The bytes written; `0` if the line does not fit @p out, with nothing written.
 */
[[nodiscard]] std::size_t FormatStoredHash(const StoredHash &stored, std::span<char> out);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_ACCESS_STORED_HASH_HPP_
