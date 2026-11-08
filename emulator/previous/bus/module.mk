# emulator/previous/bus: The NeXTbus slot's address mapping; Previous's NextBus.cpp and the NeXTdimension supply the production bus.

MODULES += emulator/previous/bus
emulator/previous/bus.interface :=
emulator/previous/bus.sources :=
emulator/previous/bus.depends :=
emulator/previous/bus.test_depends := core/testing
emulator/previous/bus.tests := emulator/previous/bus/bus_test
emulator/previous/bus/bus_test.sources := emulator/previous/bus/bus_test.cpp
