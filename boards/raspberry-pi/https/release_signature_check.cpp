/**
 * @file release_signature_check.cpp
 * @brief The Pi's check of a release's signature: see `release_signature_check.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/https/release_signature_check.hpp"

#include "interface/admin-crypto/sha256.hpp"
#include "interface/admin-kernel/release_key.hpp"

#include <circle-mbedtls/threadingmodule.h>
#include <mbedtls/md.h>
#include <mbedtls/pk.h>

namespace prvsly {

void EnsureTlsThreading() {
  // Construct before SharedTrust and outlive every key, including offline ECDSA's blinding generator.
  static CircleMbedTLS::CThreadingModule threading;
}

namespace {

/** @brief An mbed TLS key context, freed when it goes. */
class PkContext {
public:
  /** @brief An empty context. */
  PkContext() { mbedtls_pk_init(&m_Context); }
  PkContext(const PkContext &) = delete;
  PkContext &operator=(const PkContext &) = delete;
  PkContext(PkContext &&) = delete;
  PkContext &operator=(PkContext &&) = delete;

  /** @brief Frees what the context holds. */
  ~PkContext() { mbedtls_pk_free(&m_Context); }

  /**
   * @brief The context, for mbed TLS's calls.
   * @return It.
   */
  [[nodiscard]] mbedtls_pk_context *Get() { return &m_Context; }

private:
  mbedtls_pk_context m_Context{};  ///< The context; empty until a key is parsed into it.
};

}  // namespace

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): the signature is admin::ReleaseSignature::Verifies()'s.
bool ReleaseSignatureCheck::Verifies(std::span<const std::uint8_t> sums, std::span<const std::uint8_t> signature) {
  return VerifyWith(sums, signature, admin::kReleaseKey);
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): manifest, signature and key are distinct byte sequences.
bool ReleaseSignatureCheck::VerifyWith(std::span<const std::uint8_t> sums, std::span<const std::uint8_t> signature, std::span<const std::uint8_t> der) {
  EnsureTlsThreading();
  crypto::Sha256 hash;
  hash.Update(sums);
  const crypto::Sha256Digest digest = hash.Finish();
  PkContext key;
  return mbedtls_pk_parse_public_key(key.Get(), der.data(), der.size()) == 0 &&
         mbedtls_pk_verify(key.Get(), MBEDTLS_MD_SHA256, digest.data(), digest.size(), signature.data(), signature.size()) == 0;
}

}  // namespace prvsly
