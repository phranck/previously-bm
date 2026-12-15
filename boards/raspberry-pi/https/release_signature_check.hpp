/**
 * @file release_signature_check.hpp
 * @brief The Pi's check of a release's signature: `SHA256SUMS.sig` verified with the release key through mbed TLS.
 *
 * The key is `admin::kReleaseKey`, which `mbedtls_pk_parse_public_key()`
 * reads as DER SubjectPublicKeyInfo. The SHA-256 of `SHA256SUMS`'s bytes is
 * the admin's own (`crypto::Sha256`), and `mbedtls_pk_verify()` checks the
 * DER-encoded ECDSA signature over it, as `scripts/build/release.py` makes it
 * with `openssl dgst -sha256 -sign`. Only a return of `0` counts: a signature
 * that does not verify, one followed by further bytes
 * (`MBEDTLS_ERR_PK_SIG_LEN_MISMATCH`), and a key that does not parse all
 * refuse. Each check parses the key afresh, so no key context is kept
 * between two installs.
 *
 * Source: mbed TLS 2.28, `include/mbedtls/pk.h` (`mbedtls_pk_parse_public_key()`,
 * `mbedtls_pk_verify()`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_HTTPS_RELEASE_SIGNATURE_CHECK_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_HTTPS_RELEASE_SIGNATURE_CHECK_HPP_

#include "interface/admin-update/release_signature.hpp"

#include <cstdint>
#include <span>

namespace prvsly {

/** @brief Install Circle's mbed TLS mutexes once, before either HTTPS or offline signature verification creates its first context. */
void EnsureTlsThreading();

/** @brief A release's signature, checked with the release key through mbed TLS. */
class ReleaseSignatureCheck final : public admin::ReleaseSignature {
public:
  /**
   * @brief Checks a signature over a release's `SHA256SUMS` with `admin::kReleaseKey`.
   * @param sums The bytes of `SHA256SUMS`, as downloaded.
   * @param signature The bytes of `SHA256SUMS.sig`, as downloaded: a DER-encoded ECDSA signature on P-256.
   * @return `true` only where mbed TLS verifies @p signature over the SHA-256 of @p sums with the release key; `false` otherwise.
   */
  [[nodiscard]] bool Verifies(std::span<const std::uint8_t> sums, std::span<const std::uint8_t> signature) override;

  /** @brief Verify a manifest against the caller's pinned SubjectPublicKeyInfo.
   * @param sums Exact manifest bytes.
   * @param signature DER signature.
   * @param der Trusted P-256 public key.
   * @return True only on complete verification. */
  [[nodiscard]] static bool VerifyWith(std::span<const std::uint8_t> sums, std::span<const std::uint8_t> signature, std::span<const std::uint8_t> der);
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_HTTPS_RELEASE_SIGNATURE_CHECK_HPP_
