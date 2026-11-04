/**
 * @file sha256.hpp
 * @brief SHA-256 and HMAC-SHA-256, as FIPS 180-4 and RFC 2104 have them.
 *
 * What the password hash (`scrypt.hpp`) is built on. Both take their input in
 * pieces, so a caller never needs the whole message in one buffer. Pure, so
 * `sha256_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_CRYPTO_SHA256_HPP_
#define PRVSLY_INTERFACE_ADMIN_CRYPTO_SHA256_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::crypto {

/// The bytes of a SHA-256 digest: `32`.
inline constexpr std::size_t kSha256Bytes = 32;

/// The bytes of one block SHA-256 takes at a time: `64`.
inline constexpr std::size_t kSha256BlockBytes = 64;

/// The words of the running hash: `8`, which FIPS 180-4 names `a` to `h`.
inline constexpr std::size_t kSha256StateWords = 8;

/// The running hash at the start: FIPS 180-4's initial values, section 5.3.3.
inline constexpr std::array<std::uint32_t, kSha256StateWords> kSha256InitialState{0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
                                                                                  0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U};

/// A SHA-256 digest.
using Sha256Digest = std::array<std::uint8_t, kSha256Bytes>;

/** @brief A SHA-256 hash being computed. */
class Sha256 {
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
  [[nodiscard]] Sha256Digest Finish();

private:
  /**
   * @brief Mixes one block into the state.
   * @param block `kSha256BlockBytes` bytes.
   */
  void Compress(std::span<const std::uint8_t, kSha256BlockBytes> block);

  /// The eight words of the running hash; FIPS 180-4's initial values at the start.
  std::array<std::uint32_t, kSha256StateWords> m_State = kSha256InitialState;
  std::array<std::uint8_t, kSha256BlockBytes> m_Block{};  ///< The bytes waiting for a whole block; none at the start.
  std::size_t m_nBuffered = 0;                            ///< How many of `m_Block` are filled, from `0` to `63`; `0` at the start.
  std::uint64_t m_nBytes = 0;                             ///< The bytes of the message so far; `0` at the start.
};

/** @brief An HMAC-SHA-256 being computed under one key. */
class HmacSha256 {
public:
  /**
   * @brief Starts a message under a key.
   * @param key Any bytes, any length; one longer than a block is hashed first.
   */
  explicit HmacSha256(std::span<const std::uint8_t> key);

  /**
   * @brief Takes more of the message.
   * @param data Any bytes, also none.
   */
  void Update(std::span<const std::uint8_t> data) { m_Inner.Update(data); }

  /**
   * @brief Ends the message and gives its code.
   * @return The code of the message under the key. The object is spent after
   *         it.
   */
  [[nodiscard]] Sha256Digest Finish();

private:
  Sha256 m_Inner;                                          ///< The hash of the key's inner pad and the message.
  std::array<std::uint8_t, kSha256BlockBytes> m_OuterPad{};  ///< The key's outer pad, for `Finish()`.
};

}  // namespace prvsly::crypto

#endif  // PRVSLY_INTERFACE_ADMIN_CRYPTO_SHA256_HPP_
