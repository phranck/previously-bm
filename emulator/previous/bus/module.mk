# emulator/previous/bus: The NeXTbus with the CPU board alone, every other slot empty, and the NeXTdimension's calls doing nothing.

MODULES += emulator/previous/bus
emulator/previous/bus.interface :=
emulator/previous/bus.sources := emulator/previous/bus/next_bus.cpp
emulator/previous/bus.depends :=
emulator/previous/bus.test_depends := core/testing
emulator/previous/bus.tests := emulator/previous/bus/bus_test
emulator/previous/bus/bus_test.sources := emulator/previous/bus/bus_test.cpp
