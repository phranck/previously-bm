/**
 * @file temporary_file.cpp
 * @brief Previous's temporary files, in memory: see `prefix.h`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/host/prefix.h"

#include <cstddef>

namespace {

/// What a temporary file holds at most: 256 KiB, `262144` bytes, set aside
/// as the file is opened. Previous's only one is `previous.cfg` on its way
/// to being saved, which is a few kilobytes. A write past it is cut short
/// (`fmemopen.c` in newlib on the Pi).
constexpr std::size_t kTemporaryFileBytes = std::size_t{256} * std::size_t{1024};

/// The mode a temporary file is opened in: `"w+"`, reading and writing,
/// from empty.
constexpr const char *kTemporaryFileMode = "w+";

}  // namespace

FILE *prvsly_temporary_file() {
  return fmemopen(nullptr, kTemporaryFileBytes, kTemporaryFileMode);
}
