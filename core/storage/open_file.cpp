/**
 * @file open_file.cpp
 * @brief A file opened through C's stdio: see `open_file.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/storage/open_file.hpp"

#include <sys/types.h>

#include <limits>

namespace prvsly {

namespace {

/// The mode `FileUse::Read` opens in: `"rb"`, as it is, from its start.
constexpr const char *kReadMode = "rb";
/// The mode `FileUse::Write` opens in: `"wb"`, whole, in place of what it
/// held.
constexpr const char *kWriteMode = "wb";
/// The mode `FileUse::Update` opens in: `"rb+"`, read and changed in place.
constexpr const char *kUpdateMode = "rb+";
/// The size of the items stdio reads and writes: `1` byte, so its count is
/// the bytes it moved.
constexpr std::size_t kItemBytes = 1;

/**
 * @brief The stdio mode of a use.
 * @param use Any use.
 * @return Its mode: `kReadMode`, `kWriteMode` or `kUpdateMode`; `kReadMode`
 *         for a value outside the enumeration, which opens nothing that
 *         isn't there and changes nothing.
 */
const char *ModeOf(FileUse use) {
  switch (use) {
    case FileUse::Write:
      return kWriteMode;
    case FileUse::Update:
      return kUpdateMode;
    case FileUse::Read:
      break;
  }
  return kReadMode;
}

}  // namespace

OpenFile::OpenFile(const char *path, FileUse use) : m_File(std::fopen(path, ModeOf(use))) {}

OpenFile::~OpenFile() { static_cast<void>(Close()); }

std::size_t OpenFile::Read(std::span<std::byte> out) {
  return IsOpen() ? std::fread(out.data(), kItemBytes, out.size(), m_File) : 0;
}

bool OpenFile::Write(std::span<const std::byte> data) {
  return IsOpen() && std::fwrite(data.data(), kItemBytes, data.size(), m_File) == data.size();
}

bool OpenFile::Seek(std::uint64_t offset) {
  if (!IsOpen() || offset > static_cast<std::uint64_t>(std::numeric_limits<off_t>::max())) {
    return false;
  }
  return fseeko(m_File, static_cast<off_t>(offset), SEEK_SET) == 0;
}

bool OpenFile::Close() {
  if (!IsOpen()) {
    return false;
  }
  const bool closed = std::fclose(m_File) == 0;
  m_File = nullptr;
  return closed;
}

}  // namespace prvsly
