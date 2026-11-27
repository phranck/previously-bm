/**
 * @file prvsly_mbedtls_config.h
 * @brief What Previously changes in circle-stdlib's configuration of mbed TLS, as mbed TLS's `MBEDTLS_USER_CONFIG_FILE`.
 *
 * circle-stdlib configures mbed TLS in `include/circle-mbedtls/config-circle-mbedtls.h`,
 * which includes this file at its end (`prvsly_mbedtls_files.h` names
 * both). `scripts/build/libraries.mk` builds the library with it, and
 * `scripts/build/kernel.mk` the code that includes mbed TLS's headers, so
 * both see the same configuration.
 * Nothing here changes the layout of a structure mbed TLS defines, so
 * circle-stdlib's own `libcircle-mbedtls`, built without this file, still
 * fits.
 *
 * Source: mbed TLS 2.28, `include/mbedtls/config.h` (`MBEDTLS_HAVE_TIME_DATE`,
 * `MBEDTLS_USER_CONFIG_FILE`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_MBEDTLS_CONFIG_H_
#define PRVSLY_MBEDTLS_CONFIG_H_

/// mbed TLS reads the calendar time, so a certificate outside its dates fails its check. circle-stdlib leaves it off, and without it every certificate counts as within its dates. The time comes from newlib's `time()`, which reads Circle's clock, which NTP sets (`boards/raspberry-pi/network/clock.hpp`).
#define MBEDTLS_HAVE_TIME_DATE

#endif  // PRVSLY_MBEDTLS_CONFIG_H_
