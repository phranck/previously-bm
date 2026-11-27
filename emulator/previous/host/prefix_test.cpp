/**
 * @file prefix_test.cpp
 * @brief Calls the SCSI profiler hooks in a build without the profiler.
 *
 * The test has no recorder or hook definitions to link against. It passes only
 * when the C header's no-op forms compile, link and can be called. The file
 * hooks have no such forms, because the front end times every read and write
 * of a disk image in every build (`host_file_read_begin()` in `prefix.h`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/host/prefix.h"

int main() {
  host_scsi_write_begin();
  host_scsi_write_end();
  return 0;
}
