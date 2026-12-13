# interface/admin-access: Who may change something: the stored password, who is signed in, and how often a source may guess.

MODULES += interface/admin-access
interface/admin-access.interface := interface/admin-access/attempts.hpp interface/admin-access/claim_code.hpp interface/admin-access/kept_sessions_text.hpp interface/admin-access/memory_password_file.hpp interface/admin-access/password.hpp interface/admin-access/password_change.hpp interface/admin-access/password_file.hpp interface/admin-access/password_request.hpp interface/admin-access/random_check.hpp interface/admin-access/sessions.hpp interface/admin-access/source_address.hpp interface/admin-access/stored_hash.hpp
interface/admin-access.sources := interface/admin-access/attempts.cpp interface/admin-access/claim_code.cpp interface/admin-access/kept_sessions_text.cpp interface/admin-access/password.cpp interface/admin-access/password_request.cpp interface/admin-access/random_check.cpp interface/admin-access/sessions.cpp interface/admin-access/stored_hash.cpp
interface/admin-access.depends := core/memory core/numbers core/text interface/admin-crypto
interface/admin-access.test_depends := core/testing
interface/admin-access.tests := interface/admin-access/attempts_test interface/admin-access/claim_code_test interface/admin-access/kept_sessions_text_test interface/admin-access/password_test interface/admin-access/password_change_test interface/admin-access/password_request_test interface/admin-access/random_check_test interface/admin-access/sessions_test interface/admin-access/stored_hash_test
# What the stored line (stored_hash.hpp) is built from: its own code and the checks that say what a line of Raspberry Pi Imager is, with Openwall's yescrypt as the host tests build it (scripts/build/host_tests.mk).
interface/admin-access/stored_hash_sources := interface/admin-access/stored_hash.cpp core/text/hex_text.cpp core/text/span_writer.cpp interface/admin-crypto/same_bytes.cpp interface/admin-crypto/sha256.cpp interface/admin-crypto/sha256_crypt.cpp interface/admin-crypto/yescrypt.cpp $(YESCRYPT_TEST_OBJECTS)
# What the password (password.hpp) is built from: its rule, its stored line and the hashes under both. A test of another module that asks the rule links these too.
interface/admin-access/password_sources := interface/admin-access/password.cpp core/text/utf8.cpp interface/admin-crypto/scrypt.cpp $(interface/admin-access/stored_hash_sources)
interface/admin-access/stored_hash_test.sources := interface/admin-access/stored_hash_test.cpp $(interface/admin-access/stored_hash_sources)
interface/admin-access/password_test.sources := interface/admin-access/password_test.cpp interface/admin-access/random_check.cpp interface/admin-access/sessions.cpp $(interface/admin-access/password_sources)
interface/admin-access/password_change_test.sources := interface/admin-access/password_change_test.cpp interface/admin-access/sessions.cpp $(interface/admin-access/password_sources)
interface/admin-access/password_request_test.sources := interface/admin-access/password_request_test.cpp interface/admin-access/password_request.cpp
interface/admin-access/sessions_test.sources := interface/admin-access/sessions_test.cpp interface/admin-access/sessions.cpp core/text/hex_text.cpp interface/admin-crypto/same_bytes.cpp
interface/admin-access/attempts_test.sources := interface/admin-access/attempts_test.cpp interface/admin-access/attempts.cpp
interface/admin-access/random_check_test.sources := interface/admin-access/random_check_test.cpp interface/admin-access/random_check.cpp
interface/admin-access/claim_code_test.sources := interface/admin-access/claim_code_test.cpp interface/admin-access/claim_code.cpp interface/admin-crypto/same_bytes.cpp
interface/admin-access/kept_sessions_text_test.sources := interface/admin-access/kept_sessions_text_test.cpp interface/admin-access/kept_sessions_text.cpp core/text/hex_text.cpp core/text/span_writer.cpp
