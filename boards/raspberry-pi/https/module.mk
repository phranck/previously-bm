# boards/raspberry-pi/https: The Pi's DNS and TLS for the admin's HTTPS client, with mbed TLS and Mozilla's root certificates, and the check of a release's signature with the release key.

MODULES += boards/raspberry-pi/https
boards/raspberry-pi/https.interface := boards/raspberry-pi/https/ca_bundle.hpp boards/raspberry-pi/https/log_source.hpp boards/raspberry-pi/https/pi_transport.hpp boards/raspberry-pi/https/release_signature_check.hpp
boards/raspberry-pi/https.sources := boards/raspberry-pi/https/pi_transport.cpp boards/raspberry-pi/https/release_signature_check.cpp
boards/raspberry-pi/https.depends := boards/raspberry-pi/circle boards/raspberry-pi/log boards/raspberry-pi/network interface/admin-crypto interface/admin-fetch interface/admin-kernel interface/admin-update
boards/raspberry-pi/https.test_depends := core/testing
boards/raspberry-pi/https.tests := boards/raspberry-pi/https/release_signature_check_test
# The check with mbed TLS's own files, built for the host with only what verifying a signature reaches (host/prvsly_mbedtls_verify_config.h).
boards/raspberry-pi/https/mbedtls_library := third_party/circle-stdlib/libs/mbedtls/library
boards/raspberry-pi/https/release_signature_check_test.sources := boards/raspberry-pi/https/release_signature_check_test.cpp boards/raspberry-pi/https/release_signature_check.cpp third_party/circle-stdlib/src/circle-mbedtls/threadingmodule.cpp interface/admin-crypto/sha256.cpp
boards/raspberry-pi/https/release_signature_check_test.flags := $(PRVSLY_MBEDTLS_VERIFY_FLAGS)
boards/raspberry-pi/https/release_signature_check_test.c_sources := $(addprefix $(boards/raspberry-pi/https/mbedtls_library)/,pk.c pk_wrap.c pkparse.c ecdsa.c ecp.c ecp_curves.c bignum.c asn1parse.c asn1write.c oid.c md.c sha256.c hmac_drbg.c platform_util.c constant_time.c threading.c)
