/**
 * @file sha256_crypt.cpp
 * @brief sha256crypt, as Ulrich Drepper's "Unix crypt using SHA-256" of
 *        2008 has it, for the check in `sha256_crypt.hpp`.
 *
 * The comments name the steps of that specification's algorithm.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-crypto/sha256_crypt.hpp"

#include "core/memory/span_at.hpp"
#include "core/text/text_bytes.hpp"
#include "interface/admin-crypto/crypt_alphabet.hpp"
#include "interface/admin-crypto/same_bytes.hpp"
#include "interface/admin-crypto/sha256.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::crypto {

namespace {

/// A round whose number divides by this leaves the salt out (step 21 d): `3`.
constexpr std::uint32_t kRoundsBetweenNoSalt = 3;

/// A round whose number divides by this leaves the password out once (step 21 e): `7`.
constexpr std::uint32_t kRoundsBetweenNoPassword = 7;

/// How often the salt is hashed for its digest beside the first byte of digest A (step 18): `16`.
constexpr std::size_t kSaltRepeatsBase = 16;

/// The bits one character of the hash holds: `6`.
constexpr std::uint32_t kBitsPerChar = 6;

/// The bits of a character's value: `0x3f`.
constexpr std::uint32_t kCharMask = 0x3fU;

/// The bits of a byte: `8`.
constexpr std::uint32_t kBitsPerByte = 8;

/// The characters three bytes of the digest are written as: `4`.
constexpr std::size_t kCharsPerTriple = 4;

/// The characters the digest's last two bytes are written as: `3`.
constexpr std::size_t kCharsOfTail = 3;

/// The digest's bytes in the order the hash writes them, three to four characters, the first the highest.
constexpr std::array<std::array<std::size_t, 3>, 10> kTriples{{
    {0, 10, 20}, {21, 1, 11}, {12, 22, 2}, {3, 13, 23}, {24, 4, 14},
    {15, 25, 5}, {6, 16, 26}, {27, 7, 17}, {18, 28, 8}, {9, 19, 29},
}};

/// The digest's last two bytes, which follow the triples, the first the higher.
constexpr std::array<std::size_t, 2> kTail{31, 30};

/// The hash of a line, as text.
using HashText = std::array<char, kSha256CryptHashChars>;

/**
 * @brief Hashes a sequence of bytes repeated to a length.
 * @param hash The hash that takes them.
 * @param bytes The bytes to repeat, at least one.
 * @param length How many bytes to hash: @p bytes whole as often as it fits, then its start.
 */
void UpdateRepeated(Sha256 &hash, std::span<const std::uint8_t> bytes, std::size_t length) {
  for (; length >= bytes.size(); length -= bytes.size()) {
    hash.Update(bytes);
  }
  hash.Update(bytes.first(length));
}

/**
 * @brief The digest sha256crypt makes of a password and a salt in `kSha256CryptRounds` rounds.
 * @param password The password's bytes, any, also none.
 * @param salt The salt's characters as bytes, `1` to `kSha256CryptSaltCharsMax`.
 * @param yield Called every `kSha256CryptYieldEvery` rounds; may be null.
 * @return The digest, which `Encode()` writes as the line's hash.
 */
Sha256Digest Digest(std::span<const std::uint8_t> password, std::span<const std::uint8_t> salt, ScryptYield yield) {
  // Steps 4 to 8: digest B of password, salt, password.
  Sha256 alternate;
  alternate.Update(password);
  alternate.Update(salt);
  alternate.Update(password);
  const Sha256Digest digest_b = alternate.Finish();
  // Steps 1 to 3 and 9 to 12: digest A of password, salt, B to the password's length, and B or the password for each
  // bit of that length.
  Sha256 first;
  first.Update(password);
  first.Update(salt);
  UpdateRepeated(first, digest_b, password.size());
  for (std::size_t bits = password.size(); bits > 0; bits >>= 1U) {
    if ((bits & 1U) != 0) {
      first.Update(digest_b);
    } else {
      first.Update(password);
    }
  }
  Sha256Digest digest_a = first.Finish();
  // Steps 13 to 16: digest DP of the password, once for each of its bytes. P is DP repeated to the password's length.
  Sha256 password_hash;
  for (std::size_t count = 0; count < password.size(); ++count) {
    password_hash.Update(password);
  }
  const Sha256Digest digest_p = password_hash.Finish();
  // Steps 17 to 20: digest DS of the salt, 16 + A[0] times. S is its start, as long as the salt.
  Sha256 salt_hash;
  for (std::size_t count = 0; count < kSaltRepeatsBase + digest_a.front(); ++count) {
    salt_hash.Update(salt);
  }
  const Sha256Digest digest_s = salt_hash.Finish();
  const std::span<const std::uint8_t> sequence_s = std::span<const std::uint8_t>{digest_s}.first(salt.size());
  // Step 21: each round hashes the digest before it with P and S.
  for (std::uint32_t round = 0; round < kSha256CryptRounds; ++round) {
    const bool odd = (round & 1U) != 0;
    Sha256 hash;
    if (odd) {
      UpdateRepeated(hash, digest_p, password.size());
    } else {
      hash.Update(digest_a);
    }
    if (round % kRoundsBetweenNoSalt != 0) {
      hash.Update(sequence_s);
    }
    if (round % kRoundsBetweenNoPassword != 0) {
      UpdateRepeated(hash, digest_p, password.size());
    }
    if (odd) {
      hash.Update(digest_a);
    } else {
      UpdateRepeated(hash, digest_p, password.size());
    }
    digest_a = hash.Finish();
    if (yield != nullptr && (round + 1) % kSha256CryptYieldEvery == 0) {
      yield();
    }
  }
  return digest_a;
}

/**
 * @brief Writes a digest as the hash of a line (step 22).
 * @param digest The digest of `Digest()`.
 * @return The `kSha256CryptHashChars` characters, in crypt(3)'s alphabet.
 */
HashText Encode(const Sha256Digest &digest) {
  HashText text{};
  std::size_t written = 0;
  const std::span<const std::uint8_t> bytes{digest};
  const auto append = [&text, &written](std::uint32_t word, std::size_t chars) {
    for (std::size_t count = 0; count < chars; ++count) {
      At(std::span<char>{text}, written) = kCryptAlphabet.at(word & kCharMask);
      ++written;
      word >>= kBitsPerChar;
    }
  };
  for (const std::array<std::size_t, 3> &triple : kTriples) {
    std::uint32_t word = 0;
    for (const std::size_t index : triple) {
      word = (word << kBitsPerByte) | At(bytes, index);
    }
    append(word, kCharsPerTriple);
  }
  std::uint32_t tail = 0;
  for (const std::size_t index : kTail) {
    tail = (tail << kBitsPerByte) | At(bytes, index);
  }
  append(tail, kCharsOfTail);
  return text;
}

/** @brief The salt and the hash of a line. */
struct LineParts {
  std::string_view salt;  ///< The salt's characters; empty by default, which no line has.
  std::string_view hash;  ///< The hash's characters; empty by default, which no line has.
};

/**
 * @brief Cuts a line into its salt and its hash.
 * @param line Any text.
 * @return The parts; both empty for a text `IsSha256CryptLine()` refuses.
 */
LineParts Parts(std::string_view line) {
  if (!line.starts_with(kSha256CryptSetting)) {
    return {};
  }
  const std::string_view rest = line.substr(kSha256CryptSetting.size());
  const std::size_t salt_end = rest.find('$');
  if (salt_end == std::string_view::npos) {
    return {};
  }
  const LineParts parts{.salt = rest.substr(0, salt_end), .hash = rest.substr(salt_end + 1)};
  if (parts.salt.empty() || parts.salt.size() > kSha256CryptSaltCharsMax || parts.hash.size() != kSha256CryptHashChars ||
      !IsCryptText(parts.salt) || !IsCryptText(parts.hash)) {
    return {};
  }
  return parts;
}

}  // namespace

bool IsSha256CryptLine(std::string_view line) { return !Parts(line).hash.empty(); }

bool Sha256CryptMatches(std::span<const std::uint8_t> password, std::string_view line, ScryptYield yield) {
  const LineParts parts = Parts(line);
  if (parts.hash.empty() || password.size() > kSha256CryptPasswordBytesMax) {
    return false;
  }
  const HashText made = Encode(Digest(password, BytesOfText(parts.salt), yield));
  return SameBytes(BytesOfText(std::string_view{made.data(), made.size()}), BytesOfText(parts.hash));
}

}  // namespace prvsly::crypto
