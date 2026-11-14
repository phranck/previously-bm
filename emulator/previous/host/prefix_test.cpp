/**
 * @file prefix_test.cpp
 * @brief Calls File_Write's profiler hooks in a build without the profiler.
 *
 * The test has no recorder or hook definitions to link against. It passes only
 * when the C header's no-op forms compile, link and can be called.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/host/prefix.h"

int main() {
  host_file_write_begin();
  host_file_write_end();
  return 0;
}
