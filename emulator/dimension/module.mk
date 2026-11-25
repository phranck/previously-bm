# emulator/dimension: The NeXTdimension's standalone i860XR core, based on MAME's BSD-licensed decoder and a board-specific bus, its translator of hot instruction pairs into AArch64 code, the loop that runs it on a core of its own, and the rest of an i860 that only waits.

MODULES += emulator/dimension
emulator/dimension.interface := emulator/dimension/i860.hpp emulator/dimension/i860_faults.hpp emulator/dimension/i860_fingerprint.hpp emulator/dimension/i860_rest.hpp emulator/dimension/i860_runner.hpp emulator/dimension/i860_translator.hpp emulator/dimension/a64_emitter.hpp emulator/dimension/code_memory.hpp
emulator/dimension.sources := emulator/dimension/i860.cpp emulator/dimension/i860_runner.cpp emulator/dimension/i860_translator.cpp emulator/dimension/a64_emitter.cpp emulator/dimension/code_memory.cpp
emulator/dimension.depends := third_party/mame-i860/i860dec.hxx
emulator/dimension.test_depends := core/testing
emulator/dimension.tests := emulator/dimension/a64_emitter_test emulator/dimension/i860_test emulator/dimension/i860_rest_test emulator/dimension/i860_runner_threads_test
emulator/dimension/i860_test.sources := emulator/dimension/i860_test.cpp emulator/dimension/i860.cpp emulator/dimension/i860_runner.cpp emulator/dimension/i860_translator.cpp emulator/dimension/a64_emitter.cpp emulator/dimension/code_memory.cpp
emulator/dimension/a64_emitter_test.sources := emulator/dimension/a64_emitter_test.cpp emulator/dimension/a64_emitter.cpp
emulator/dimension/i860_rest_test.sources := emulator/dimension/i860_rest_test.cpp
emulator/dimension/i860_runner_threads_test.sources := emulator/dimension/i860_runner_threads_test.cpp emulator/dimension/i860_runner.cpp
emulator/dimension/i860_runner_threads_test.sanitizers := thread
