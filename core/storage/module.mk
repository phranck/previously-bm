# core/storage: The card's partition grown to the card, a file's modified time as FAT stores it, a path on a FatFs volume, the owner of a file opened through C's stdio, and the turn at the files both the admin and the emulator write.

MODULES += core/storage
core/storage.interface := core/storage/emmc_runtime.hpp core/storage/emmc.hpp core/storage/boot_medium.hpp core/storage/card_partition.hpp core/storage/fat_stamp.hpp core/storage/little_endian.hpp core/storage/memory_card.hpp core/storage/open_file.hpp core/storage/shared_files.hpp
core/storage.sources := core/storage/emmc.cpp core/storage/card_partition.cpp core/storage/fat_stamp.cpp core/storage/open_file.cpp core/storage/shared_files.cpp
# The card in memory the partition's tests grow, which no kernel builds.
ifdef HOST_TESTS
core/storage.sources += core/storage/memory_card.cpp
endif
core/storage.depends := core/memory
core/storage.test_depends := core/testing
core/storage.tests := core/storage/emmc_test core/storage/card_partition_test core/storage/fat_stamp_test core/storage/open_file_test
core/storage/fat_stamp_test.sources := core/storage/fat_stamp_test.cpp core/storage/fat_stamp.cpp
core/storage/open_file_test.sources := core/storage/open_file_test.cpp core/storage/open_file.cpp
core/storage/card_partition_test.sources := core/storage/card_partition_test.cpp core/storage/card_partition.cpp core/storage/memory_card.cpp
core/storage/emmc_test.sources := core/storage/emmc_test.cpp core/storage/emmc.cpp core/storage/memory_card.cpp
