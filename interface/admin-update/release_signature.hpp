/**
 * @file release_signature.hpp
 * @brief The check that a release's `SHA256SUMS` is the one the release key signed.
 *
 * `SHA256SUMS.sig` is an ECDSA signature on the curve P-256 over the SHA-256
 * of `SHA256SUMS`'s bytes, DER-encoded, made with the private half of the
 * release key, whose public half is `kReleaseKey` in
 * `interface/admin-kernel/release_key.hpp` (`docs/releasing.md`). The check
 * needs mbed TLS, which only a board includes, so the Pi's check is
 * `boards/raspberry-pi/https/release_signature_check.hpp`, and the install's
 * host tests give one of their own.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UPDATE_RELEASE_SIGNATURE_HPP_
#define PRVSLY_INTERFACE_ADMIN_UPDATE_RELEASE_SIGNATURE_HPP_

#include <cstdint>
#include <span>

namespace prvsly::admin {

/** @brief Whether a signature over a release's list of digests verifies. */
class ReleaseSignature {
public:
  ReleaseSignature() = default;
  ReleaseSignature(const ReleaseSignature &) = delete;
  ReleaseSignature &operator=(const ReleaseSignature &) = delete;
  ReleaseSignature(ReleaseSignature &&) = delete;
  ReleaseSignature &operator=(ReleaseSignature &&) = delete;
  virtual ~ReleaseSignature() = default;

  /**
   * @brief Checks a signature over a release's `SHA256SUMS` with the release key.
   * @param sums The bytes of `SHA256SUMS`, as downloaded.
   * @param signature The bytes of `SHA256SUMS.sig`, as downloaded.
   * @return `true` only where @p signature is the release key's signature over @p sums; `false` for any other bytes and where the check cannot be made.
   */
  [[nodiscard]] virtual bool Verifies(std::span<const std::uint8_t> sums, std::span<const std::uint8_t> signature) = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_UPDATE_RELEASE_SIGNATURE_HPP_
