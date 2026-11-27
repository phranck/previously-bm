//
// open_file_test.cpp
//
// Tests the owner of a file opened through C's stdio (core/storage/open_file.hpp),
// in a folder the test makes and removes again: a file that isn't there
// opens for none of the uses, a file written whole and read back, written
// again in place of what it held, changed in place where it is opened for
// updating, closed once, closed by the owner's end, and a place past what
// the system can seek to refused.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/storage/open_file.hpp"

#include "core/testing/check.hpp"

#include <unistd.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

namespace {

using prvsly::FileUse;
using prvsly::OpenFile;
using prvsly::test::Check;

constexpr const char *kName = "open file";

/// What the test writes first: `"previously"`.
constexpr std::string_view kFirst = "previously";
/// What it writes in place of that: `"next"`, shorter, so a file not
/// written whole would still hold the rest of `kFirst`.
constexpr std::string_view kSecond = "next";
/// Where the update changes the file: at byte `2`, inside `kSecond`.
constexpr std::uint64_t kUpdateAt = 2;
/// What the update writes there: `"XT"`, so the file reads `"neXT"`.
constexpr std::string_view kUpdate = "XT";
/// What the file holds after the update: `"neXT"`.
constexpr std::string_view kUpdated = "neXT";
/// The room the test reads into: `64` bytes, more than any file it writes.
constexpr std::size_t kBufferBytes = 64;

/**
 * @brief A text's bytes, as `OpenFile::Write()` takes them.
 * @param text Any text.
 * @return Its bytes.
 */
std::span<const std::byte> BytesOf(std::string_view text) { return std::as_bytes(std::span{text}); }

/**
 * @brief A file's text, as the system reads it, without `OpenFile`.
 * @param path The file.
 * @return Its text; empty for a file that isn't there.
 */
std::string TextOf(const std::filesystem::path &path) {
  std::ifstream file{path, std::ios::binary};
  return {std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
}

/**
 * @brief Reads a whole file through `OpenFile`.
 * @param path The file.
 * @return Its text, as far as `kBufferBytes` reach; empty if it did not open.
 */
std::string ReadBack(const std::string &path) {
  std::array<std::byte, kBufferBytes> buffer{};
  OpenFile file(path.c_str(), FileUse::Read);
  const std::size_t bytes = file.Read(buffer);
  std::string text(bytes, '\0');
  for (std::size_t index = 0; index < bytes; ++index) {
    text.at(index) = static_cast<char>(buffer.at(index));
  }
  return text;
}

/**
 * @brief A file that isn't there, and one in a folder that isn't.
 * @param folder The test's folder.
 */
void TestMissing(const std::filesystem::path &folder) {
  const std::string path = (folder / "missing").string();
  OpenFile read(path.c_str(), FileUse::Read);
  OpenFile update(path.c_str(), FileUse::Update);
  Check(!read.IsOpen() && !update.IsOpen() && !std::filesystem::exists(path), kName,
        "a file that isn't there opens neither for reading nor for updating, and isn't made");
  std::array<std::byte, kBufferBytes> buffer{};
  Check(read.Read(buffer) == 0 && !read.Write(BytesOf(kFirst)) && !read.Seek(0) && !read.Close(), kName,
        "a file that didn't open reads nothing, writes nothing, seeks nowhere and doesn't close");
  const std::string elsewhere = (folder / "gone" / "file").string();
  OpenFile write(elsewhere.c_str(), FileUse::Write);
  Check(!write.IsOpen(), kName, "a file in a folder that isn't there doesn't open for writing");
  Check(FileUse{} == FileUse::Read, kName, "the default use is reading");
}

/**
 * @brief A file written, closed, read back and written again.
 * @param folder The test's folder.
 */
void TestWritten(const std::filesystem::path &folder) {
  const std::string path = (folder / "written").string();
  OpenFile file(path.c_str(), FileUse::Write);
  Check(file.IsOpen() && file.Write(BytesOf(kFirst)), kName, "a file opened for writing is made and takes all it is given");
  Check(file.Close() && !file.IsOpen(), kName, "it closes, and is no longer open");
  Check(!file.Close() && !file.Write(BytesOf(kFirst)), kName, "a closed file closes no second time and writes nothing");
  Check(TextOf(path) == kFirst && ReadBack(path) == kFirst, kName, "it holds what was written, and reads back so");
  {
    OpenFile again(path.c_str(), FileUse::Write);
    Check(again.Write(BytesOf(kSecond)), kName, "a second writer takes the shorter text");
  }
  Check(TextOf(path) == kSecond, kName, "and the owner's end closes the file, which now holds that text whole and nothing of the first");
}

/**
 * @brief A file changed in place, and a place too far to seek to.
 * @param folder The test's folder.
 */
void TestUpdated(const std::filesystem::path &folder) {
  const std::string path = (folder / "updated").string();
  std::ofstream{path, std::ios::binary} << kSecond;
  OpenFile file(path.c_str(), FileUse::Update);
  std::array<std::byte, kUpdate.size()> read{};
  Check(file.IsOpen() && file.Seek(kUpdateAt) && file.Read(read) == read.size() &&
            static_cast<char>(read.front()) == kSecond.at(kUpdateAt),
        kName, "a file opened for updating reads from the place it seeks to");
  Check(file.Seek(kUpdateAt) && file.Write(BytesOf(kUpdate)) && file.Close(), kName,
        "and writes there");
  Check(TextOf(path) == kUpdated, kName, "which changes those bytes and leaves the rest and the length as they were");
  OpenFile far(path.c_str(), FileUse::Update);
  Check(!far.Seek(std::numeric_limits<std::uint64_t>::max()), kName, "a place past what the system can seek to is refused");
}

}  // namespace

int main() {
  std::string pattern = (std::filesystem::temp_directory_path() / "prvsly-open-file-XXXXXX").string();
  if (mkdtemp(pattern.data()) == nullptr) {
    Check(false, kName, "the test's folder is made");
    return prvsly::test::Finish();
  }
  TestMissing(pattern);
  TestWritten(pattern);
  TestUpdated(pattern);
  std::error_code ignored;
  std::filesystem::remove_all(pattern, ignored);
  return prvsly::test::Finish();
}
