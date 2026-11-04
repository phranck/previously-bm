# core/storage: A file's modified time as FAT stores it, and a path on a FatFs volume.

MODULES += core/storage
core/storage.interface := core/storage/fat_stamp.hpp
core/storage.sources := core/storage/fat_stamp.cpp
core/storage.depends := core/memory
core/storage.test_depends := core/testing
core/storage.tests := core/storage/fat_stamp_test
core/storage/fat_stamp_test.sources := core/storage/fat_stamp_test.cpp core/storage/fat_stamp.cpp
