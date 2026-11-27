# core/testing: The harness every host test reports through.

MODULES += core/testing
core/testing.interface := core/testing/across_threads.hpp core/testing/allocation_failure.hpp core/testing/check.hpp core/testing/file_text.hpp core/testing/hex_string.hpp
core/testing.sources :=
ifdef HOST_TESTS
core/testing.sources := core/testing/allocation_failure.cpp
endif
core/testing.depends := core/text
core/testing.tests := 
