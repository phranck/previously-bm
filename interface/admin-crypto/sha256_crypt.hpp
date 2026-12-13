/**
 * @file sha256_crypt.hpp
 * @brief A password checked against the sha256crypt line of Raspberry Pi Imager.
 *
 * Raspberry Pi Imager up to 1.9.6 hashes the password of its customization
 * with sha256crypt, Ulrich Drepper's "Unix crypt using SHA-256", and a later
 * Imager keeps such a hash it saved and writes it again. The admin keeps the
 * line as it is and checks a password against it, so the Pi never knows the
 * password.
 *
 * A sha256crypt line may name its rounds, and the time of a check grows with
 * them. The Imager names none, which stands for `kSha256CryptRounds`, so the
 * check takes a line without rounds alone and refuses every other. It needs
 * no working memory beyond a few hundred bytes of stack. Pure, so
 * `sha256_crypt_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_CRYPTO_SHA256_CRYPT_HPP_
#define PRVSLY_INTERFACE_ADMIN_CRYPTO_SHA256_CRYPT_HPP_

#include "interface/admin-crypto/scrypt.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::crypto {

/// The start of every line the check takes: sha256crypt, with the salt right behind it and no `rounds=`.
inline constexpr std::string_view kSha256CryptSetting = "$5$";

/// The rounds of a line that names none, which are the rounds of every line the check takes: `5000`.
inline constexpr std::uint32_t kSha256CryptRounds = 5000;

/// How many rounds pass between two calls of the yield: `1000`.
inline constexpr std::uint32_t kSha256CryptYieldEvery = 1000;

/// The most characters of salt a line holds: `16`. The fewest is `1`.
inline constexpr std::size_t kSha256CryptSaltCharsMax = 16;

/// The characters of hash every line holds: `43`, which are 32 bytes.
inline constexpr std::size_t kSha256CryptHashChars = 43;

/// The longest line the check takes: the setting, `kSha256CryptSaltCharsMax` of salt, a `$` and the hash, `63` bytes.
inline constexpr std::size_t kSha256CryptLineBytesMax =
    kSha256CryptSetting.size() + kSha256CryptSaltCharsMax + 1 + kSha256CryptHashChars;

/**
 * The most bytes of password the check hashes: `512`, the most the admin
 * takes (`admin::kPasswordBytesMax`). sha256crypt hashes the password once
 * for each of its bytes, so its work grows with the square of the length.
 */
inline constexpr std::size_t kSha256CryptPasswordBytesMax = 512;

/**
 * @brief Whether a text is a sha256crypt line the check takes.
 * @param line Any text, without a line end.
 * @return `true` for `kSha256CryptSetting`, then `1` to
 *         `kSha256CryptSaltCharsMax` characters of salt, a `$` and
 *         `kSha256CryptHashChars` characters of hash, salt and hash in
 *         crypt(3)'s alphabet (`crypt_alphabet.hpp`). `false` for everything
 *         else: a line that names its rounds, whose `=` is not of that
 *         alphabet, a line of another hash, and one cut short.
 */
[[nodiscard]] bool IsSha256CryptLine(std::string_view line);

/**
 * @brief Checks a password against a sha256crypt line.
 * @param password The password's bytes, any, also none.
 * @param line The line, as `IsSha256CryptLine()` takes it.
 * @param yield Called every `kSha256CryptYieldEvery` rounds, on the caller's
 *        thread; may be null.
 * @return `true` if @p password hashes to @p line, compared in time that
 *         does not tell where two hashes differ (`same_bytes.hpp`). `false`
 *         for another password, a line `IsSha256CryptLine()` refuses, and a
 *         password of more than `kSha256CryptPasswordBytesMax` bytes.
 */
[[nodiscard]] bool Sha256CryptMatches(std::span<const std::uint8_t> password, std::string_view line, ScryptYield yield);

}  // namespace prvsly::crypto

#endif  // PRVSLY_INTERFACE_ADMIN_CRYPTO_SHA256_CRYPT_HPP_
