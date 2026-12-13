# boards/desktop/card-system: The program that puts a system onto a release's card image: the disk and the ROMs unpacked from the own mirror's archive with the Pi's own reader, and previous.cfg for the NeXTcube Turbo starting that disk.

MODULES += boards/desktop/card-system
boards/desktop/card-system.desktop := 1
# A program of its own, which scripts/build/desktop.mk links apart from the simulator.
boards/desktop/card-system.program := card-system
boards/desktop/card-system.interface := boards/desktop/card-system/card_files.hpp
boards/desktop/card-system.sources := boards/desktop/card-system/card_files.cpp boards/desktop/card-system/card_system.cpp
boards/desktop/card-system.depends := core/memory core/settings core/text interface/admin-crypto interface/admin-disks interface/admin-machine interface/admin-setup
boards/desktop/card-system.test_depends := core/testing
boards/desktop/card-system.tests := boards/desktop/card-system/card_files_test
# What the program and its test link besides their own file, sorted, because two of the sets share files.
boards/desktop/card-system/files_sources = $(sort boards/desktop/card-system/card_files.cpp $(interface/admin-machine/config_sources) interface/admin-setup/seven_zip.cpp \
                                             interface/admin-setup/disk_unpacker.cpp interface/admin-setup/lzma_allocator.cpp interface/admin-crypto/sha1.cpp \
                                             interface/admin-disks/known_systems.cpp interface/admin-disks/card_name.cpp interface/admin-disks/card_layout.cpp \
                                             $(interface/admin-disks/test_support_sources))
boards/desktop/card-system.program_sources = boards/desktop/card-system/card_system.cpp $(boards/desktop/card-system/files_sources)
boards/desktop/card-system/card_files_test.sources = boards/desktop/card-system/card_files_test.cpp $(boards/desktop/card-system/files_sources)
boards/desktop/card-system/card_files_test.c_sources := third_party/lzma-sdk/LzmaDec.c
boards/desktop/card-system/card_files_test.flags := $(LZMA_SDK_INCLUDE) -lz
