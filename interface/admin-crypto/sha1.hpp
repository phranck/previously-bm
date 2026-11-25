/**
 * @file sha1.hpp
 * @brief SHA-1, as FIPS 180-4 has it.
 *
 * What a downloaded CD image is checked with where its catalog entry names a
 * SHA-1 digest, which is what archive.org lists for its files. SHA-1 is no
 * longer collision resistant, so it only compares a file with a digest a
 * trusted catalog gives, never anything an attacker could choose both sides
 * of. It takes its input in pieces, so a caller never needs the whole message
 * in one buffer. Pure, so `sha1_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_CRYPTO_SHA1_HPP_
#define PRVSLY_INTERFACE_ADMIN_CRYPTO_SHA1_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::crypto {

/// The bytes of a SHA-1 digest: `20`.
inline constexpr std::size_t kSha1Bytes = 20;

/// The bytes of one block SHA-1 takes at a time: `64`.
inline constexpr std::size_t kSha1BlockBytes = 64;

/// The words of the running hash: `5`, which FIPS 180-4 names `H0` to `H4`.
inline constexpr std::size_t kSha1StateWords = 5;

/// The running hash at the start: FIPS 180-4's initial values, section 5.3.1.
inline constexpr std::array<std::uint32_t, kSha1StateWords> kSha1InitialState{0x67452301U, 0xefcdab89U, 0x98badcfeU, 0x10325476U,
                                                                              0xc3d2e1f0U};

/// A SHA-1 digest.
using Sha1Digest = std::array<std::uint8_t, kSha1Bytes>;

/** @brief A SHA-1 hash being computed. */
class Sha1 {
public:
  /**
   * @brief Takes more of the message.
   * @param data Any bytes, also none.
   */
  void Update(std::span<const std::uint8_t> data);

  /**
   * @brief Ends the message and gives its digest.
   * @return The digest of every byte given to `Update()` since the start or
   *         the last `Finish()`. The hash then starts again, empty.
   */
  [[nodiscard]] Sha1Digest Finish();

private:
  /**
   * @brief Mixes one block into the state.
   * @param block `kSha1BlockBytes` bytes.
   */
  void Compress(std::span<const std::uint8_t, kSha1BlockBytes> block);

  /// The five words of the running hash; FIPS 180-4's initial values at the start.
  std::array<std::uint32_t, kSha1StateWords> m_State = kSha1InitialState;
  std::array<std::uint8_t, kSha1BlockBytes> m_Block{};  ///< The bytes waiting for a whole block; none at the start.
  std::size_t m_nBuffered = 0;                          ///< How many of `m_Block` are filled, from `0` to `63`; `0` at the start.
  std::uint64_t m_nBytes = 0;                           ///< The bytes of the message so far; `0` at the start.
};

}  // namespace prvsly::crypto

#endif  // PRVSLY_INTERFACE_ADMIN_CRYPTO_SHA1_HPP_
