# emulator/dimension: The NeXTdimension's standalone i860XR core, based on MAME's BSD-licensed decoder and a board-specific synchronous bus.

MODULES += emulator/dimension
emulator/dimension.interface := emulator/dimension/i860.hpp
emulator/dimension.sources := emulator/dimension/i860.cpp
emulator/dimension.depends := third_party/mame-i860/i860dec.hxx
emulator/dimension.test_depends := core/testing
emulator/dimension.tests := emulator/dimension/i860_test
emulator/dimension/i860_test.sources := emulator/dimension/i860_test.cpp emulator/dimension/i860.cpp
