#
# How mbed TLS is configured, for the library's build
# (scripts/build/libraries.mk) and for the kernel's code that includes its
# headers (scripts/build/kernel.mk), so both see the same configuration.
#

# What Previously changes in circle-stdlib's configuration of mbed TLS; both
# builds include it from its folder.
PRVSLY_MBEDTLS_USER_CONFIG := boards/raspberry-pi/https/include/prvsly_mbedtls_config.h
# The header that names circle-stdlib's configuration and Previously's for
# mbed TLS; both builds put it in front of every file they compile with
# mbed TLS's headers.
PRVSLY_MBEDTLS_FILES := boards/raspberry-pi/https/include/prvsly_mbedtls_files.h
PRVSLY_MBEDTLS_FLAGS := -include $(abspath $(PRVSLY_MBEDTLS_FILES))
