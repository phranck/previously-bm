/**
 * @file file_write_test.cpp
 * @brief Runs Previous's real File_Write() and injects its fwrite() and fflush() results.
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
std::size_t s_WriteBegins = 0;
std::size_t s_WriteEnds = 0;
/// The bytes the last begin was given; `0` before the first.
std::uint32_t s_BeginBytes = 0;
bool s_WriteFails = false;
bool s_FlushFails = false;

}  // namespace

extern "C" {

size_t PrvslyTestWrite(const void *data, size_t size, size_t count, FILE *file) {
  return s_WriteFails ? 0 : std::fwrite(data, size, count, file);
}

int PrvslyTestFlush(FILE *file) {
  ++s_FlushCalls;
  return s_FlushFails ? EOF : std::fflush(file);
}

void host_file_write_begin(std::uint32_t size) {
  ++s_WriteBegins;
  s_BeginBytes = size;
}

void host_file_write_end(void) { ++s_WriteEnds; }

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
  Check(s_WriteBegins == 1 && s_WriteEnds == 1, kName, "the successful write is one profiler step");
  Check(s_BeginBytes == sizeof data, kName, "and its begin is told the bytes asked for");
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
  const std::size_t begins_before = s_WriteBegins;
  const std::size_t ends_before = s_WriteEnds;
  s_FlushFails = true;
  Check(!File_Write(data, sizeof data, 0, file), kName, "a failed flush makes its own File_Write fail");
  Check(s_FlushCalls == 2 && s_HostWrites == writes_before, kName,
        "and no successful write is reported to the front end");
  Check(s_WriteBegins == begins_before + 1 && s_WriteEnds == ends_before + 1, kName,
        "the failed flush still completes its profiler step");
  s_FlushFails = false;
  Check(File_Write(data, sizeof data, 0, file), kName, "a later retry succeeds");
  Check(s_FlushCalls == 3 && s_HostWrites == writes_before + 1, kName, "and reports that retry");
  Check(s_WriteBegins == begins_before + 2 && s_WriteEnds == ends_before + 2, kName, "and the retry is a second step");
  std::fclose(file);
}

void TestAWriteFailureCompletesItsStep() {
  FILE *file = std::tmpfile();
  Check(file != nullptr, kName, "a real temporary file is open for the write failure");
  std::uint8_t data[] = {6, 7};
  const std::size_t writes_before = s_HostWrites;
  const std::size_t begins_before = s_WriteBegins;
  const std::size_t ends_before = s_WriteEnds;
  s_WriteFails = true;
  Check(!File_Write(data, sizeof data, 0, file), kName, "a failed fwrite makes its own File_Write fail");
  Check(s_HostWrites == writes_before, kName, "and no write is reported to the front end");
  Check(s_WriteBegins == begins_before + 1 && s_WriteEnds == ends_before + 1, kName,
        "the failed write completes its profiler step");
  Check(s_BeginBytes == sizeof data, kName, "and its begin is told the bytes asked for");
  s_WriteFails = false;
  Check(File_Write(data, sizeof data, 0, file), kName, "a later write succeeds");
  std::fclose(file);
}

void TestEveryRefusalCompletesItsStep() {
  std::uint8_t data[] = {9};
  const std::size_t begins_before = s_WriteBegins;
  const std::size_t ends_before = s_WriteEnds;
  Check(!File_Write(nullptr, sizeof data, 0, nullptr), kName, "missing input and file are refused");
  Check(!File_Write(data, sizeof data, 0, nullptr), kName, "a missing file is refused");
  FILE *file = std::tmpfile();
  Check(file != nullptr, kName, "a real temporary file is open for an invalid offset");
  Check(!File_Write(data, sizeof data, -1, file), kName, "an invalid seek is refused");
  Check(s_WriteBegins == begins_before + 3 && s_WriteEnds == ends_before + 3, kName,
        "every early return completes its profiler step");
  std::fclose(file);
}

}  // namespace

int main() {
  TestFileWriteFlushesItsOwnCommand();
  TestAFlushFailureIsTheWritesOwnFailure();
  TestAWriteFailureCompletesItsStep();
  TestEveryRefusalCompletesItsStep();
  return prvsly::test::Finish();
}
