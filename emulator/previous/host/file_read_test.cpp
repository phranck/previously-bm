/**
 * @file file_read_test.cpp
 * @brief Runs Previous's real File_Read() and checks its profiler step and
 *        the bytes it tells the front end.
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

constexpr const char *kName = "file read";
std::size_t s_ReadBegins = 0;
std::size_t s_ReadEnds = 0;
/// The bytes the last begin was given; `0` before the first.
std::uint32_t s_ReadBytes = 0;

}  // namespace

extern "C" {

void host_file_read_begin(uint32_t size) {
  ++s_ReadBegins;
  s_ReadBytes = size;
}

void host_file_read_end(void) { ++s_ReadEnds; }

}  // extern "C"

int main() {
  std::uint8_t data[] = {1, 2, 3, 4};
  FILE *file = std::tmpfile();
  Check(file != nullptr && std::fwrite(data, 1, sizeof data, file) == sizeof data, kName, "a real temporary file holds the input");
  std::rewind(file);
  std::uint8_t read[sizeof data]{};
  Check(File_Read(read, sizeof read, 0, file), kName, "the read succeeds");
  Check(std::equal(std::begin(data), std::end(data), std::begin(read)), kName, "the bytes are the input's");
  Check(s_ReadBegins == 1 && s_ReadEnds == 1, kName, "the successful read is one profiler step");
  Check(s_ReadBytes == sizeof read, kName, "and its begin is told the bytes asked for");
  std::fclose(file);
  return prvsly::test::Finish();
}
