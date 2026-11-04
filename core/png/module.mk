# core/png: A picture of RGB pixels written as a PNG file, with zlib's deflate.

MODULES += core/png
core/png.interface := core/png/png_writer.hpp
core/png.sources := core/png/png_writer.cpp
core/png.depends := core/memory
core/png.test_depends := core/testing
core/png.tests := core/png/png_writer_test
core/png/png_writer_test.sources := core/png/png_writer_test.cpp core/png/png_writer.cpp
# The host's zlib, which the tests read the file back with as well; the kernel and the desktop simulator link third_party/zlib's.
core/png/png_writer_test.flags := -lz
