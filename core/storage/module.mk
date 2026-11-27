# core/storage: A file's modified time as FAT stores it, a path on a FatFs volume, the owner of a file opened through C's stdio, and the turn at the files both the admin and the emulator write.

MODULES += core/storage
core/storage.interface := core/storage/fat_stamp.hpp core/storage/open_file.hpp core/storage/shared_files.hpp
core/storage.sources := core/storage/fat_stamp.cpp core/storage/open_file.cpp core/storage/shared_files.cpp
core/storage.depends := core/memory
core/storage.test_depends := core/testing
core/storage.tests := core/storage/fat_stamp_test core/storage/open_file_test
core/storage/fat_stamp_test.sources := core/storage/fat_stamp_test.cpp core/storage/fat_stamp.cpp
core/storage/open_file_test.sources := core/storage/open_file_test.cpp core/storage/open_file.cpp
