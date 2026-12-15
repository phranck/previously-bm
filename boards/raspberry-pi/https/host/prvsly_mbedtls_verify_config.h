/**
 * @file prvsly_mbedtls_verify_config.h
 * @brief mbed TLS configured for the host test of a release's signature check (`release_signature_check_test.cpp`): only what parsing a public key on P-256 and verifying an ECDSA signature reach.
 *
 * The Pi builds mbed TLS with circle-stdlib's configuration
 * (`prvsly_mbedtls_files.h`), which turns on RSA, TLS and much more. The host
 * test compiles only the library's files that the check reaches, so it turns
 * on only those modules, with the options of the Pi's configuration that
 * change how a signature is verified: the assembly of the big numbers
 * (`MBEDTLS_HAVE_ASM`) and the fast reduction of the NIST curves
 * (`MBEDTLS_ECP_NIST_OPTIM`). The code that verifies is the same file in
 * both builds.
 *
 * Source: mbed TLS 2.28, `include/mbedtls/config.h` and
 * `include/mbedtls/check_config.h`, which requires each module listed here
 * for the ones before it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_MBEDTLS_VERIFY_CONFIG_H_
#define PRVSLY_MBEDTLS_VERIFY_CONFIG_H_

/// The big numbers' inline assembly, as the Pi's configuration has it.
#define MBEDTLS_HAVE_ASM
/// Big numbers, which the curve's arithmetic stands on.
#define MBEDTLS_BIGNUM_C
/// Elliptic curves.
#define MBEDTLS_ECP_C
/// The curve P-256, the release key's.
#define MBEDTLS_ECP_DP_SECP256R1_ENABLED
/// The fast reduction of the NIST curves, as the Pi's configuration has it.
#define MBEDTLS_ECP_NIST_OPTIM
/// ECDSA, the release signature's algorithm.
#define MBEDTLS_ECDSA_C
/// Reading DER, which the key and the signature are written in.
#define MBEDTLS_ASN1_PARSE_C
/// Writing DER, which `MBEDTLS_ECDSA_C` requires.
#define MBEDTLS_ASN1_WRITE_C
/// The object identifiers a key names its algorithm and curve with.
#define MBEDTLS_OID_C
/// The message digests' table, which `mbedtls_pk_verify()` reads the digest's length from.
#define MBEDTLS_MD_C
/// SHA-256, the digest the signature is over.
#define MBEDTLS_SHA256_C
/// HMAC_DRBG, which the curve's arithmetic draws its blinding from where the caller gives no random generator, as `mbedtls_pk_verify()` gives none; the Pi's configuration has it, and `ecp.c` takes it before CTR_DRBG.
#define MBEDTLS_HMAC_DRBG_C
/// Require the same mutex callbacks for HMAC_DRBG as the Pi.
#define MBEDTLS_THREADING_C
/// Use Circle's threading module even when no HTTPS connection exists.
#define MBEDTLS_THREADING_ALT
/// The key layer.
#define MBEDTLS_PK_C
/// Reading a public key.
#define MBEDTLS_PK_PARSE_C

#include "mbedtls/check_config.h"

#endif  // PRVSLY_MBEDTLS_VERIFY_CONFIG_H_
