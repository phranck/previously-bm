/**
 * @file prefix_test.cpp
 * @brief Calls the file and SCSI profiler hooks in a build without the profiler.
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
  host_scsi_write_begin();
  host_scsi_write_end();
  host_file_read_begin();
  host_file_read_end();
  return 0;
}
