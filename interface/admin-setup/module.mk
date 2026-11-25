# interface/admin-setup: A system's disk taken from its 7z archive: where the disk lies, read from the archive's headers, and the disk unpacked piece by piece with the LZMA SDK's decoder and checked against its CRC.

MODULES += interface/admin-setup
interface/admin-setup.interface := interface/admin-setup/archive_files_test.hpp interface/admin-setup/disk_unpacker.hpp interface/admin-setup/lzma_allocator.hpp interface/admin-setup/seven_zip.hpp
interface/admin-setup.sources := interface/admin-setup/disk_unpacker.cpp interface/admin-setup/lzma_allocator.cpp interface/admin-setup/seven_zip.cpp
interface/admin-setup.depends := core/memory interface/admin-disks
interface/admin-setup.test_depends := core/testing
interface/admin-setup.tests := interface/admin-setup/seven_zip_test interface/admin-setup/disk_unpacker_test
interface/admin-setup/seven_zip_test.sources := interface/admin-setup/seven_zip_test.cpp interface/admin-setup/seven_zip.cpp interface/admin-setup/lzma_allocator.cpp
interface/admin-setup/seven_zip_test.c_sources := third_party/lzma-sdk/LzmaDec.c
interface/admin-setup/seven_zip_test.flags := $(LZMA_SDK_INCLUDE) -lz
interface/admin-setup/disk_unpacker_test.sources := interface/admin-setup/disk_unpacker_test.cpp $(interface/admin-setup.sources)
interface/admin-setup/disk_unpacker_test.c_sources := third_party/lzma-sdk/LzmaDec.c
interface/admin-setup/disk_unpacker_test.flags := $(LZMA_SDK_INCLUDE) -lz
