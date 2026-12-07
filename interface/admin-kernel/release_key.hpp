/**
 * @file release_key.hpp
 * @brief The public key a release's signature is checked with, before a Pi installs a kernel from a release.
 *
 * A release of Previously on GitHub carries the two kernels, `SHA256SUMS` over them, and `SHA256SUMS.sig`, the
 * signature of `SHA256SUMS`'s bytes: ECDSA on the curve P-256 over their SHA-256, DER-encoded
 * (`scripts/build/release.py`, `docs/releasing.md`). The private half of the key lives only in the release Mac's
 * login Keychain, as the generic password `previously-bm-release-signing-key`; this is its public half.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_KERNEL_RELEASE_KEY_HPP_
#define PRVSLY_INTERFACE_ADMIN_KERNEL_RELEASE_KEY_HPP_

#include <array>
#include <cstddef>
#include <cstdint>

namespace prvsly::admin {

/// The bytes of `kReleaseKey`: `91`, the DER SubjectPublicKeyInfo of an uncompressed point on P-256.
inline constexpr std::size_t kReleaseKeyBytes = 91;

/**
 * @brief The release key's public half, as DER SubjectPublicKeyInfo, which `mbedtls_pk_parse_public_key()` reads.
 *
 * A Pi installs a release's kernel only where `SHA256SUMS.sig` verifies with this key and the kernel's digest is
 * the one `SHA256SUMS` lists for it. `scripts/build/release.py` reads the bytes between the braces to check a
 * draft's signature before it publishes, so the release script and the kernel always check with the same key.
 * `release.py --create-key` printed them when it made the pair; a new key pair leaves every Pi with this one
 * unable to install a release signed with the new one.
 */
inline constexpr std::array<std::uint8_t, kReleaseKeyBytes> kReleaseKey{
    0x30, 0x59, 0x30, 0x13, 0x06, 0x07, 0x2a, 0x86, 0x48, 0xce, 0x3d, 0x02,
    0x01, 0x06, 0x08, 0x2a, 0x86, 0x48, 0xce, 0x3d, 0x03, 0x01, 0x07, 0x03,
    0x42, 0x00, 0x04, 0xfb, 0x53, 0xed, 0x23, 0xd4, 0x27, 0xbe, 0xc8, 0x62,
    0x21, 0x1d, 0xec, 0xa7, 0x27, 0x7b, 0x4e, 0x26, 0x45, 0x77, 0x2a, 0x69,
    0x89, 0x8d, 0x76, 0x79, 0xce, 0xde, 0x20, 0x31, 0x7a, 0xa7, 0xab, 0x4b,
    0xc8, 0xc3, 0xda, 0x0c, 0x5c, 0xc5, 0x71, 0x4b, 0x51, 0x31, 0x00, 0x23,
    0x5b, 0xba, 0xd2, 0xdb, 0x3d, 0x7d, 0x29, 0x2d, 0x8f, 0xb5, 0xc8, 0x67,
    0x27, 0xd5, 0xf4, 0x11, 0x2d, 0x11, 0x08,
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_KERNEL_RELEASE_KEY_HPP_
