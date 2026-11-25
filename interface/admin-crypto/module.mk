# interface/admin-crypto: SHA-1, SHA-256 and HMAC-SHA-256, and scrypt over them for the admin's password.

MODULES += interface/admin-crypto
interface/admin-crypto.interface := interface/admin-crypto/sha1.hpp interface/admin-crypto/sha256.hpp interface/admin-crypto/same_bytes.hpp interface/admin-crypto/scrypt.hpp
interface/admin-crypto.sources := interface/admin-crypto/same_bytes.cpp interface/admin-crypto/sha1.cpp interface/admin-crypto/sha256.cpp interface/admin-crypto/scrypt.cpp
interface/admin-crypto.depends := core/memory
interface/admin-crypto.test_depends := core/testing core/text
interface/admin-crypto.tests := interface/admin-crypto/same_bytes_test interface/admin-crypto/scrypt_test interface/admin-crypto/sha1_test interface/admin-crypto/sha256_test
interface/admin-crypto/sha1_test.sources := interface/admin-crypto/sha1_test.cpp interface/admin-crypto/sha1.cpp core/text/hex_text.cpp
interface/admin-crypto/sha256_test.sources := interface/admin-crypto/sha256_test.cpp interface/admin-crypto/sha256.cpp core/text/hex_text.cpp
interface/admin-crypto/scrypt_test.sources := interface/admin-crypto/scrypt_test.cpp interface/admin-crypto/scrypt.cpp interface/admin-crypto/sha256.cpp core/text/hex_text.cpp
interface/admin-crypto/same_bytes_test.sources := interface/admin-crypto/same_bytes_test.cpp interface/admin-crypto/same_bytes.cpp
