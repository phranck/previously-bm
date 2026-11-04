# core/storage: A file's modified time as FAT stores it, a path on a FatFs volume, and the owner of a file opened through C's stdio.

MODULES += core/storage
core/storage.interface := core/storage/fat_stamp.hpp core/storage/open_file.hpp
core/storage.sources := core/storage/fat_stamp.cpp core/storage/open_file.cpp
core/storage.depends := core/memory
core/storage.test_depends := core/testing
core/storage.tests := core/storage/fat_stamp_test core/storage/open_file_test
core/storage/fat_stamp_test.sources := core/storage/fat_stamp_test.cpp core/storage/fat_stamp.cpp
core/storage/open_file_test.sources := core/storage/open_file_test.cpp core/storage/open_file.cpp
