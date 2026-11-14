# core/memory: Checked indexing of spans, numbers in a span of bytes, arrays on the heap, memory counted in megabytes, and the C++ Core Guidelines' mark of an owning pointer.

MODULES += core/memory
core/memory.interface := core/memory/big_endian.hpp core/memory/heap_array.hpp core/memory/megabytes.hpp core/memory/owner.hpp core/memory/span_at.hpp
core/memory.sources :=
core/memory.depends :=
core/memory.test_depends := core/testing
core/memory.tests := core/memory/big_endian_test core/memory/megabytes_test core/memory/span_at_test core/memory/heap_array_test
core/memory/big_endian_test.sources := core/memory/big_endian_test.cpp
core/memory/megabytes_test.sources := core/memory/megabytes_test.cpp
core/memory/span_at_test.sources := core/memory/span_at_test.cpp
core/memory/heap_array_test.sources := core/memory/heap_array_test.cpp core/testing/allocation_failure.cpp
