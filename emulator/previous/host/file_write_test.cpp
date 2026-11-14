/**
 * @file file_write_test.cpp
 * @brief Runs Previous's real File_Write() and injects its fflush() result.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>

extern "C" {
#include "third_party/previous/src/includes/file.h"
}

namespace {

using prvsly::test::Check;

constexpr const char *kName = "file write";
std::size_t s_FlushCalls = 0;
std::size_t s_HostWrites = 0;
std::uint32_t s_HostBytes = 0;
bool s_FlushFails = false;

}  // namespace

extern "C" {

int PrvslyTestFlush(FILE *file) {
  ++s_FlushCalls;
  return s_FlushFails ? EOF : std::fflush(file);
}

void host_file_written(std::uint32_t size) {
  ++s_HostWrites;
  s_HostBytes += size;
}

}  // extern "C"

namespace {

void TestFileWriteFlushesItsOwnCommand() {
  FILE *file = std::tmpfile();
  Check(file != nullptr, kName, "a real temporary file is open");
  std::uint8_t data[] = {1, 2, 3, 4};
  Check(File_Write(data, sizeof data, 0, file), kName, "the write succeeds");
  Check(s_FlushCalls == 1 && s_HostWrites == 1 && s_HostBytes == sizeof data, kName,
        "the command flushes its stream before reporting success");
  std::rewind(file);
  std::uint8_t read[sizeof data]{};
  Check(std::fread(read, 1, sizeof read, file) == sizeof read && std::equal(std::begin(data), std::end(data), std::begin(read)),
        kName, "and the bytes are readable in that command");
  std::fclose(file);
}

void TestAFlushFailureIsTheWritesOwnFailure() {
  FILE *file = std::tmpfile();
  Check(file != nullptr, kName, "a real temporary file is open for the failure");
  std::uint8_t data[] = {5, 6, 7, 8};
  const std::size_t writes_before = s_HostWrites;
  s_FlushFails = true;
  Check(!File_Write(data, sizeof data, 0, file), kName, "a failed flush makes its own File_Write fail");
  Check(s_FlushCalls == 2 && s_HostWrites == writes_before, kName,
        "and no successful write is reported to the front end");
  s_FlushFails = false;
  Check(File_Write(data, sizeof data, 0, file), kName, "a later retry succeeds");
  Check(s_FlushCalls == 3 && s_HostWrites == writes_before + 1, kName, "and reports that retry");
  std::fclose(file);
}

}  // namespace

int main() {
  TestFileWriteFlushesItsOwnCommand();
  TestAFlushFailureIsTheWritesOwnFailure();
  return prvsly::test::Finish();
}
