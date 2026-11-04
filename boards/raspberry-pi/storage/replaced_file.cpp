/**
 * @file replaced_file.cpp
 * @brief Files on the card that are replaced whole: see `replaced_file.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/storage/replaced_file.hpp"

#include "boards/raspberry-pi/storage/card.hpp"
#include "core/text/text_line.hpp"

namespace prvsly::card {

namespace {

/**
 * @brief Reads one file into a buffer.
 * @param path The file's path on the card.
 * @param buffer Where its bytes go, as many as fit.
 * @return How much was read, and whether the file could be opened and holds more; `absent` is set if the card says there is no such file; `from_new_file` is never set.
 */
ReplacedRead ReadFile(std::string_view path, std::span<char> buffer) {
  File file;
  const Result opened = file.Open(path, Mode::Read);
  if (opened != Result::Ok) {
    return {.absent = opened == Result::NotFound};
  }
  std::size_t read = 0;
  if (file.Read(buffer, read) != Result::Ok) {
    read = 0;
  }
  return {.length = read, .opened = true, .truncated = read == buffer.size() && !file.AtEnd(), .from_new_file = false, .absent = false};
}

}  // namespace

TextLine NewFilePath(std::string_view path) {
  TextLine line;
  line << path << kNewSuffix;
  return line.View().size() == path.size() + kNewSuffix.size() ? line : TextLine{};
}

bool PutNewInPlace(std::string_view path) {
  const TextLine new_path = NewFilePath(path);
  if (new_path.View().empty()) {
    return false;
  }
  // FatFs renames only onto a name that isn't taken. ReadReplaced() reads the
  // new file if the Pi loses its power before the rename.
  const Result removed = Remove(path);
  return (removed == Result::Ok || removed == Result::NotFound) && Rename(new_path.View(), path) == Result::Ok;
}

ReplacedRead ReadReplaced(std::string_view path, std::span<char> buffer) {
  ReplacedRead read = ReadFile(path, buffer);
  const TextLine new_path = NewFilePath(path);
  if (!read.opened && !new_path.View().empty()) {
    // WriteReplaced() was cut off between writing the new file and renaming it.
    const bool main_absent = read.absent;
    read = ReadFile(new_path.View(), buffer);
    read.from_new_file = read.opened;
    read.absent = read.absent && main_absent;
  }
  return read;
}

bool WriteReplaced(std::string_view path, std::span<const char> bytes) {
  const TextLine new_path = NewFilePath(path);
  File file;
  if (new_path.View().empty() || file.Open(new_path.View(), Mode::Write) != Result::Ok) {
    return false;
  }
  const bool complete = file.Write(bytes) == Result::Ok;
  if (file.Close() != Result::Ok || !complete) {
    static_cast<void>(Remove(new_path.View()));  // A broken new file is never read: the old one is still there.
    return false;
  }
  return PutNewInPlace(path);
}

}  // namespace prvsly::card
