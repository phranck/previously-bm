# emulator/previous/dimension: Previous's board-facing adapter around the independent NeXTdimension i860 core.

MODULES += emulator/previous/dimension
emulator/previous/dimension.interface := emulator/previous/dimension/i860.hpp emulator/previous/dimension/i860cfg.h
emulator/previous/dimension.sources := emulator/previous/dimension/i860.cpp
emulator/previous/dimension.depends := emulator/dimension third_party/previous/src/dimension/dimension.hpp third_party/previous/src/dimension/nd_nbic.hpp
emulator/previous/dimension.test_depends :=
emulator/previous/dimension.tests :=
