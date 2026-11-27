/**
 * @file ca_bundle.hpp
 * @brief The root certificates the Pi's HTTPS client trusts.
 *
 * Mozilla's root certificates, from curl's extract, kept in this tree as
 * `third_party/ca-certificates/cacert.pem` (its README names the version)
 * and compiled into the kernel by
 * `scripts/build/ca_bundle.py` (`scripts/build/ca_bundle.mk`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_HTTPS_CA_BUNDLE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_HTTPS_CA_BUNDLE_HPP_

#include <cstdint>
#include <span>

namespace prvsly {

/**
 * @brief The certificates in PEM.
 * @return Every byte of the bundle and the NUL after them, which mbed TLS's `mbedtls_x509_crt_parse()` needs to read PEM; it lives as long as the kernel.
 */
[[nodiscard]] std::span<const std::uint8_t> CaBundle();

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_HTTPS_CA_BUNDLE_HPP_
