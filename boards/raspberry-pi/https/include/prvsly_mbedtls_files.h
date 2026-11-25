/**
 * @file prvsly_mbedtls_files.h
 * @brief Which configuration files mbed TLS reads, for every file that is built with or against it.
 *
 * `scripts/build/mbedtls.mk` puts this file in front of each such file with
 * `-include`: mbed TLS's own sources, which `scripts/build/libraries.mk`
 * builds, and the kernel's code in `boards/raspberry-pi/https/`, which
 * `scripts/build/kernel.mk` builds. Both therefore see the same
 * configuration.
 *
 * Source: mbed TLS 2.28, `include/mbedtls/config.h` (`MBEDTLS_CONFIG_FILE`,
 * `MBEDTLS_USER_CONFIG_FILE`), and circle-stdlib v21's `Makefile`
 * (`MBED_DEFINE`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_MBEDTLS_FILES_H_
#define PRVSLY_MBEDTLS_FILES_H_

/// circle-stdlib's configuration of mbed TLS, `include/circle-mbedtls/config-circle-mbedtls.h`, which mbed TLS reads in place of its own `config.h`.
#define MBEDTLS_CONFIG_FILE <circle-mbedtls/config-circle-mbedtls.h>  // NOLINT(bugprone-macro-parentheses): a header's name, which parentheses would break

/// What Previously changes in that configuration, `prvsly_mbedtls_config.h` beside this file, which the configuration includes at its end.
#define MBEDTLS_USER_CONFIG_FILE <prvsly_mbedtls_config.h>  // NOLINT(bugprone-macro-parentheses): a header's name, which parentheses would break

#endif  // PRVSLY_MBEDTLS_FILES_H_
