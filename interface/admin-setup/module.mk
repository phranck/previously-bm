# interface/admin-setup: A system's disk taken from its 7z archive: the archive fetched from the own mirror, WinWorld or archive.org, the first that has it, where the disk and the NeXT's ROMs lie, read from the archive's headers, the ROMs copied into an empty roms folder, and the disk unpacked piece by piece with the LZMA SDK's decoder and checked against its CRC.

MODULES += interface/admin-setup
interface/admin-setup.interface := interface/admin-setup/archive_files_test.hpp interface/admin-setup/disk_unpacker.hpp interface/admin-setup/disk_write_buffer.hpp interface/admin-setup/lzma_allocator.hpp interface/admin-setup/memory_archive.hpp interface/admin-setup/seven_zip.hpp interface/admin-setup/system_fetch.hpp
interface/admin-setup.sources := interface/admin-setup/disk_unpacker.cpp interface/admin-setup/disk_write_buffer.cpp interface/admin-setup/lzma_allocator.cpp interface/admin-setup/seven_zip.cpp interface/admin-setup/system_fetch.cpp
interface/admin-setup.depends := core/memory core/next core/text interface/admin-crypto interface/admin-disks interface/admin-fetch interface/admin-frame
interface/admin-setup.test_depends := core/testing
interface/admin-setup.tests := interface/admin-setup/seven_zip_test interface/admin-setup/disk_unpacker_test interface/admin-setup/disk_write_buffer_test interface/admin-setup/system_fetch_test interface/admin-setup/mirror_archives_test
interface/admin-setup/mirror_archives_test.sources := interface/admin-setup/mirror_archives_test.cpp interface/admin-setup/disk_unpacker.cpp interface/admin-setup/lzma_allocator.cpp interface/admin-setup/seven_zip.cpp interface/admin-crypto/sha1.cpp core/text/hex_text.cpp
interface/admin-setup/mirror_archives_test.c_sources := third_party/lzma-sdk/LzmaDec.c
interface/admin-setup/mirror_archives_test.flags := $(LZMA_SDK_INCLUDE) -lz
interface/admin-setup/seven_zip_test.sources := interface/admin-setup/seven_zip_test.cpp interface/admin-setup/seven_zip.cpp interface/admin-setup/lzma_allocator.cpp
interface/admin-setup/seven_zip_test.c_sources := third_party/lzma-sdk/LzmaDec.c
interface/admin-setup/seven_zip_test.flags := $(LZMA_SDK_INCLUDE) -lz
interface/admin-setup/disk_unpacker_test.sources := interface/admin-setup/disk_unpacker_test.cpp interface/admin-setup/disk_unpacker.cpp interface/admin-setup/lzma_allocator.cpp interface/admin-setup/seven_zip.cpp
interface/admin-setup/disk_unpacker_test.c_sources := third_party/lzma-sdk/LzmaDec.c
interface/admin-setup/disk_unpacker_test.flags := $(LZMA_SDK_INCLUDE) -lz
interface/admin-setup/disk_write_buffer_test.sources := interface/admin-setup/disk_write_buffer_test.cpp interface/admin-setup/disk_write_buffer.cpp
interface/admin-setup/disk_write_buffer_test.flags := $(LZMA_SDK_INCLUDE)
interface/admin-setup/system_fetch_test.sources := interface/admin-setup/system_fetch_test.cpp $(interface/admin-setup.sources) interface/admin-disks/card_layout.cpp interface/admin-disks/card_name.cpp interface/admin-disks/job_record.cpp interface/admin-disks/known_systems.cpp interface/admin-crypto/sha1.cpp interface/admin-fetch/fetch.cpp interface/admin-fetch/response_reader.cpp interface/admin-fetch/web_address.cpp interface/admin-fetch/allowed_hosts.cpp interface/admin-http/query.cpp $(interface/admin-disks/test_support_sources)
interface/admin-setup/system_fetch_test.c_sources := third_party/lzma-sdk/LzmaDec.c
interface/admin-setup/system_fetch_test.flags := $(LZMA_SDK_INCLUDE) -lz
