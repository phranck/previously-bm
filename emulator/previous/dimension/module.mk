# emulator/previous/dimension: Previous's board-facing adapter around the independent NeXTdimension i860 core, which runs it on the machine's spare core where Previous wants the i860's thread and on the emulator's thread otherwise, and the atomic access to the board's registers that both cores change.

MODULES += emulator/previous/dimension
emulator/previous/dimension.interface := emulator/previous/dimension/i860.hpp emulator/previous/dimension/i860cfg.h emulator/previous/dimension/shared_register.hpp
emulator/previous/dimension.sources := emulator/previous/dimension/i860.cpp
emulator/previous/dimension.depends := emulator/dimension host third_party/previous/src/dimension/dimension.hpp third_party/previous/src/dimension/nd_nbic.hpp
emulator/previous/dimension.test_depends :=
emulator/previous/dimension.tests :=
