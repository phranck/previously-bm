/**
 * @file yescrypt.hpp
 * @brief A password checked against the yescrypt line of Raspberry Pi Imager.
 *
 * Raspberry Pi Imager hashes the password typed into its customization with
 * yescrypt and writes the line into the card's `user-data`. The admin keeps
 * that line as it is and checks a password against it with Openwall's
 * yescrypt (`third_party/yescrypt/`), so the Pi never knows the password.
 *
 * A yescrypt line names its own cost, and a line of a higher cost would take
 * as much time and memory as it asks for. The check therefore takes one
 * setting alone, the Imager's, and refuses every other line before it
 * computes anything. The working memory is the caller's, as scrypt's is
 * (`scrypt.hpp`), and the check hands the processor back as often as scrypt
 * does.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_CRYPTO_YESCRYPT_HPP_
#define PRVSLY_INTERFACE_ADMIN_CRYPTO_YESCRYPT_HPP_

#include "interface/admin-crypto/scrypt.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::crypto {

/**
 * The start of every line the check takes: yescrypt (`$y$`) with the flags
 * `j` (`YESCRYPT_DEFAULTS`), N `kYescryptImagerN` (`B`), r `kYescryptImagerR`
 * (`5`), and p `1`, t `0` and no ROM, which a setting leaves out. Raspberry Pi
 * Imager writes it since its version 2.0.0.
 */
inline constexpr std::string_view kYescryptImagerSetting = "$y$jB5$";

/// N of `kYescryptImagerSetting`: `16384` blocks of working memory.
inline constexpr std::size_t kYescryptImagerN = 16384;

/// r of `kYescryptImagerSetting`: `8`.
inline constexpr std::size_t kYescryptImagerR = 8;

/// The bytes of a block for each unit of r, as in scrypt: `128`.
inline constexpr std::size_t kYescryptBlockBytesPerR = 128;

/// The bytes of one block at `kYescryptImagerR`: `1024`.
inline constexpr std::size_t kYescryptBlockBytes = kYescryptBlockBytesPerR * kYescryptImagerR;

/// The blocks yescrypt works in beside the N of its memory: `3`, one for the input and two to mix in.
inline constexpr std::size_t kYescryptWorkBlocks = 3;

/// The bytes of yescrypt's three S-boxes with the flags `j` (`YESCRYPT_SBOX_12K`): `12288`.
inline constexpr std::size_t kYescryptSboxBytes = 12288;

/// The bytes yescrypt keeps behind its S-boxes for where each of them starts: `64`.
inline constexpr std::size_t kYescryptSboxStateBytes = 64;

/**
 * The bytes yescrypt works in for `kYescryptImagerSetting`: `16792640`, which
 * is 16 MiB for its memory and 15424 bytes for the rest.
 */
inline constexpr std::size_t kYescryptRegionBytes =
    (kYescryptBlockBytes * (kYescryptImagerN + kYescryptWorkBlocks)) + kYescryptSboxBytes + kYescryptSboxStateBytes;

/// The boundary yescrypt's working memory starts at: a multiple of `64` bytes.
inline constexpr std::size_t kYescryptAlignment = 64;

/**
 * The working memory `YescryptMatches()` asks for: `kYescryptRegionBytes` and
 * what a start at any address takes to reach `kYescryptAlignment`.
 */
inline constexpr std::size_t kYescryptWorkspaceBytes = kYescryptRegionBytes + kYescryptAlignment - 1;

/// The most characters of salt a line holds: `86`, which are 64 bytes. The fewest is `1`.
inline constexpr std::size_t kYescryptSaltCharsMax = 86;

/// The characters of hash every line holds: `43`, which are 32 bytes.
inline constexpr std::size_t kYescryptHashChars = 43;

/// The longest line the check takes: the setting, `kYescryptSaltCharsMax` of salt, a `$` and the hash, `137` bytes.
inline constexpr std::size_t kYescryptLineBytesMax =
    kYescryptImagerSetting.size() + kYescryptSaltCharsMax + 1 + kYescryptHashChars;

/**
 * @brief Whether a text is a yescrypt line the check takes.
 * @param line Any text, without a line end.
 * @return `true` for `kYescryptImagerSetting`, then `1` to
 *         `kYescryptSaltCharsMax` characters of salt, a `$` and
 *         `kYescryptHashChars` characters of hash, salt and hash in crypt(3)'s
 *         alphabet (`crypt_alphabet.hpp`). `false` for everything else: a
 *         line of another cost or another hash, and one cut short.
 */
[[nodiscard]] bool IsYescryptLine(std::string_view line);

/**
 * @brief Checks a password against a yescrypt line.
 *
 * One check runs at a time, as one working memory serves one check.
 *
 * @param password The password's bytes, any, also none.
 * @param line The line, as `IsYescryptLine()` takes it.
 * @param workspace Working memory of at least `kYescryptWorkspaceBytes`
 *        bytes, any contents. It holds the password's work afterwards, so
 *        the caller wipes it if it matters.
 * @param yield Called every `kScryptYieldEvery` steps of the loops that take
 *        the time, on the caller's thread; may be null.
 * @return `true` if @p password hashes to @p line, compared in time that
 *         does not tell where two hashes differ (`same_bytes.hpp`). `false`
 *         for another password, a line `IsYescryptLine()` refuses, a salt
 *         that does not decode, and a workspace that is too small.
 */
[[nodiscard]] bool YescryptMatches(std::span<const std::uint8_t> password, std::string_view line,
                                   std::span<std::uint8_t> workspace, ScryptYield yield);

}  // namespace prvsly::crypto

#endif  // PRVSLY_INTERFACE_ADMIN_CRYPTO_YESCRYPT_HPP_
