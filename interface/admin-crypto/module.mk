# interface/admin-crypto: SHA-1, SHA-256 and HMAC-SHA-256, scrypt over them for the admin's password, and the check of a password line of Raspberry Pi Imager with Openwall's yescrypt.

MODULES += interface/admin-crypto
interface/admin-crypto.interface := interface/admin-crypto/sha1.hpp interface/admin-crypto/sha256.hpp interface/admin-crypto/same_bytes.hpp interface/admin-crypto/scrypt.hpp interface/admin-crypto/crypt_alphabet.hpp interface/admin-crypto/yescrypt.hpp interface/admin-crypto/sha256_crypt.hpp
interface/admin-crypto.sources := interface/admin-crypto/same_bytes.cpp interface/admin-crypto/sha1.cpp interface/admin-crypto/sha256.cpp interface/admin-crypto/scrypt.cpp interface/admin-crypto/sha256_crypt.cpp interface/admin-crypto/yescrypt.cpp
interface/admin-crypto.depends := core/memory core/text
interface/admin-crypto.test_depends := core/testing
interface/admin-crypto.tests := interface/admin-crypto/same_bytes_test interface/admin-crypto/scrypt_test interface/admin-crypto/sha1_test interface/admin-crypto/sha256_test interface/admin-crypto/sha256_crypt_test interface/admin-crypto/yescrypt_test
interface/admin-crypto/sha1_test.sources := interface/admin-crypto/sha1_test.cpp interface/admin-crypto/sha1.cpp core/text/hex_text.cpp
interface/admin-crypto/sha256_test.sources := interface/admin-crypto/sha256_test.cpp interface/admin-crypto/sha256.cpp core/text/hex_text.cpp
interface/admin-crypto/scrypt_test.sources := interface/admin-crypto/scrypt_test.cpp interface/admin-crypto/scrypt.cpp interface/admin-crypto/sha256.cpp core/text/hex_text.cpp
interface/admin-crypto/same_bytes_test.sources := interface/admin-crypto/same_bytes_test.cpp interface/admin-crypto/same_bytes.cpp
# What a test that checks a sha256crypt line links.
interface/admin-crypto/sha256_crypt_sources := interface/admin-crypto/sha256_crypt.cpp interface/admin-crypto/sha256.cpp interface/admin-crypto/same_bytes.cpp
interface/admin-crypto/sha256_crypt_test.sources := interface/admin-crypto/sha256_crypt_test.cpp $(interface/admin-crypto/sha256_crypt_sources)
# What a test that checks a yescrypt line links: the check, and yescrypt's objects as the host tests build them.
interface/admin-crypto/yescrypt_sources := interface/admin-crypto/yescrypt.cpp $(YESCRYPT_TEST_OBJECTS)
interface/admin-crypto/yescrypt_test.sources := interface/admin-crypto/yescrypt_test.cpp $(interface/admin-crypto/yescrypt_sources) interface/admin-crypto/same_bytes.cpp
interface/admin-crypto/yescrypt_test.flags := $(YESCRYPT_INCLUDE)
