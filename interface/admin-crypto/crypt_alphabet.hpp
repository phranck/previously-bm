/**
 * @file crypt_alphabet.hpp
 * @brief The 64 characters crypt(3) writes salts and hashes in.
 *
 * A password line of crypt(3), as Raspberry Pi Imager writes it into a
 * card's `user-data`, holds its salt and its hash in these characters, six
 * bits each. The yescrypt check (`yescrypt.hpp`) and the sha256crypt check
 * (`sha256_crypt.hpp`) both read them, so the alphabet is here once.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_CRYPTO_CRYPT_ALPHABET_HPP_
#define PRVSLY_INTERFACE_ADMIN_CRYPTO_CRYPT_ALPHABET_HPP_

#include <string_view>

namespace prvsly::crypto {

/// crypt(3)'s alphabet in the order of its values: `.` is `0`, `/` is `1`, the digits `2` to `11`, `A` to `Z` `12` to `37`, `a` to `z` `38` to `63`.
inline constexpr std::string_view kCryptAlphabet = "./0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";

/**
 * @brief Whether a text is written in crypt(3)'s alphabet alone.
 * @param text Any text, also empty.
 * @return `true` if every character of @p text is one of `kCryptAlphabet`,
 *         and for an empty text; `false` once one is not, a `$` included.
 */
[[nodiscard]] constexpr bool IsCryptText(std::string_view text) {
  return text.find_first_not_of(kCryptAlphabet) == std::string_view::npos;
}

}  // namespace prvsly::crypto

#endif  // PRVSLY_INTERFACE_ADMIN_CRYPTO_CRYPT_ALPHABET_HPP_
