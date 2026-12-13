/**
 * @file stored_hash.hpp
 * @brief The line the admin's password is kept in.
 *
 * `scrypt$16384$8$1$<salt as hex>$<hash as hex>`: the same line the Python
 * service writes, so a card or a file made by either is read by both. The cost
 * in the line must be the cost the password is checked at, which is the
 * shipped cost (`crypto::ScryptCost{}`) but in the tests that hash only on
 * their way to something else (`kRigScryptCost` in
 * `interface/admin-frame/frame_rig.hpp`); a line with another one is not a
 * stored hash, because the memory a check needs is the cost, and a card must
 * not be able to ask for any amount of it.
 *
 * The file may hold a second kind of line instead: the password line of
 * Raspberry Pi Imager, which a card's first start takes over from the
 * Imager's customization as it is (`KindOfImagerLine()`). The admin never
 * writes one; a password set in the admin makes an scrypt line. Pure, so
 * `stored_hash_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_ACCESS_STORED_HASH_HPP_
#define PRVSLY_INTERFACE_ADMIN_ACCESS_STORED_HASH_HPP_

#include "interface/admin-crypto/scrypt.hpp"
#include "interface/admin-crypto/yescrypt.hpp"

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

/**
 * The most bytes a line of Raspberry Pi Imager has that the admin takes:
 * `137`, a yescrypt line with the longest salt (`crypto::kYescryptLineBytesMax`).
 */
inline constexpr std::size_t kImagerLineBytesMax = crypto::kYescryptLineBytesMax;

/** @brief How a password line of Raspberry Pi Imager is hashed. */
enum class ImagerLineKind : std::uint8_t {
  kNone,         ///< The text is no line of the Imager that the admin takes; the default.
  kYescrypt,     ///< yescrypt at the Imager's setting, `$y$jB5$` (`crypto::IsYescryptLine()`), checked with `crypto::YescryptMatches()`.
  kSha256Crypt,  ///< sha256crypt without rounds, `$5$` (`crypto::IsSha256CryptLine()`), checked with `crypto::Sha256CryptMatches()`.
};

/** @brief What a password is kept as: a salt and the hash of the password made with it. */
struct StoredHash {
  std::array<std::uint8_t, kSaltBytes> salt{};  ///< The salt; all `0` by default.
  std::array<std::uint8_t, kHashBytes> hash{};  ///< The scrypt hash; all `0` by default.
};

/**
 * @brief Reads a stored hash from a line.
 * @param line The line, with blanks or a line end around it allowed.
 * @param cost The cost the line has to name; the shipped cost, `crypto::ScryptCost{}`, by default.
 * @return The salt and hash, or `std::nullopt` unless the line is exactly
 *         `scrypt`, @p cost's N, r and p, a salt of `kSaltBytes` and a hash
 *         of `kHashBytes` as lower-case hex, in six fields divided by `$`.
 */
[[nodiscard]] std::optional<StoredHash> ParseStoredHash(std::string_view line, crypto::ScryptCost cost = {});

/**
 * @brief A line without what a file or a YAML value may have around it.
 * @param line Any text.
 * @return @p line without the blanks, tabs and line ends at its start and its end; a view into @p line.
 */
[[nodiscard]] std::string_view WithoutLineBlanks(std::string_view line);

/**
 * @brief How a password line of Raspberry Pi Imager is hashed, if the admin takes it.
 *
 * A line names its own cost, and the admin checks a password at one cost of
 * each kind alone, so a line cannot ask for more time or memory than those.
 *
 * @param line The line, without blanks around it (`WithoutLineBlanks()`).
 * @return `ImagerLineKind::kYescrypt` or `ImagerLineKind::kSha256Crypt` for a
 *         line of exactly that form, at most `kImagerLineBytesMax` bytes;
 *         `ImagerLineKind::kNone` for every other text, such as a line of
 *         another hash, of another cost, or a locked password (`!` or `*`).
 */
[[nodiscard]] ImagerLineKind KindOfImagerLine(std::string_view line);

/**
 * @brief Writes a stored hash as a line, without a line end.
 * @param stored The salt and the hash.
 * @param out Where the line goes.
 * @param cost The cost the hash was made at, which the line names; the shipped cost, `crypto::ScryptCost{}`, by default.
 * @return The bytes written; `0` if the line does not fit @p out, with nothing written.
 */
[[nodiscard]] std::size_t FormatStoredHash(const StoredHash &stored, std::span<char> out, crypto::ScryptCost cost = {});

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_ACCESS_STORED_HASH_HPP_
