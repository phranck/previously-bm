/**
 * @file scrypt.hpp
 * @brief scrypt, as RFC 7914 has it, without a single allocation.
 *
 * The admin's password is kept as an scrypt hash. The working memory a hash
 * needs is the caller's, so a failed allocation on a device that shares its
 * heap with the emulator is an answer rather than a crash, and the loops hand
 * the processor back now and then, so the emulator keeps its frames while a
 * password is checked. Pure, so `scrypt_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_CRYPTO_SCRYPT_HPP_
#define PRVSLY_INTERFACE_ADMIN_CRYPTO_SCRYPT_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::crypto {

/// The smallest N scrypt takes: `2`, the smallest power of two above `1`.
inline constexpr std::uint32_t kScryptNMin = 2;

/// The largest N scrypt takes: `1048576` (2^20), RFC 7914's fourth vector.
inline constexpr std::uint32_t kScryptNMax = 1U << 20U;

/// The largest r scrypt takes: `32`. The smallest is `1`.
inline constexpr std::uint32_t kScryptRMax = 32;

/// The largest p scrypt takes: `16`. The smallest is `1`.
inline constexpr std::uint32_t kScryptPMax = 16;

/// The most bytes of key scrypt makes: `1024`. The fewest is `1`.
inline constexpr std::size_t kScryptOutputMax = 1024;

/// How many steps of the memory-hard loops pass between two calls of the yield: `1024`.
inline constexpr std::uint32_t kScryptYieldEvery = 1024;

/// The default N: `16384`, the cost of every stored admin password.
inline constexpr std::uint32_t kScryptDefaultN = 16384;

/// The default r: `8`.
inline constexpr std::uint32_t kScryptDefaultR = 8;

/// The default p: `1`.
inline constexpr std::uint32_t kScryptDefaultP = 1;

/**
 * @brief The cost scrypt is asked for.
 *
 * Its defaults are the cost every stored admin password has, which takes
 * 16 MiB of working memory.
 */
struct ScryptCost {
  /// The CPU and memory cost N: a power of two from `kScryptNMin` to `kScryptNMax`; `kScryptDefaultN` by default.
  std::uint32_t n = kScryptDefaultN;
  /// The block size r: from `1` to `kScryptRMax`; `kScryptDefaultR` by default.
  std::uint32_t r = kScryptDefaultR;
  /// The parallelization p: from `1` to `kScryptPMax`; `kScryptDefaultP` by default.
  std::uint32_t p = kScryptDefaultP;
};

/**
 * The cheapest cost scrypt takes: N `kScryptNMin`, r and p `1`, which needs
 * 640 bytes of working memory. No stored password has it; the tests use it
 * where a hash is only on their way to something else.
 */
inline constexpr ScryptCost kScryptLeastCost{.n = kScryptNMin, .r = 1, .p = 1};

/// What `Scrypt()` calls now and then while it works; none, a null pointer, is fine too.
using ScryptYield = void (*)();

/**
 * @brief The working memory a cost needs.
 * @param cost Any cost.
 * @return `128 * r * (N + p + 2)` bytes; `0` for a cost outside the bounds of
 *         `ScryptCost`, which `Scrypt()` refuses.
 */
[[nodiscard]] std::size_t ScryptWorkspaceBytes(ScryptCost cost);

/**
 * @brief Derives a key from a password.
 * @param password Any bytes, also none.
 * @param salt Any bytes, also none.
 * @param cost The cost; `ScryptWorkspaceBytes()` must not be `0` for it.
 * @param workspace Working memory of at least `ScryptWorkspaceBytes(cost)`
 *        bytes, any contents. It holds the password's work afterwards, so
 *        the caller wipes it if it matters.
 * @param out Where the key goes: `1` to `kScryptOutputMax` bytes.
 * @param yield Called every `kScryptYieldEvery` steps of the loops that take
 *        the time; may be null.
 * @return `true` if the key is in @p out; `false` for a cost outside the
 *         bounds, a workspace that is too small, or an @p out outside its
 *         bounds, with @p out untouched.
 */
[[nodiscard]] bool Scrypt(std::span<const std::uint8_t> password, std::span<const std::uint8_t> salt, ScryptCost cost,
                          std::span<std::uint8_t> workspace, std::span<std::uint8_t> out, ScryptYield yield);

}  // namespace prvsly::crypto

#endif  // PRVSLY_INTERFACE_ADMIN_CRYPTO_SCRYPT_HPP_
