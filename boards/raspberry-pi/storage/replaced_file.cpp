/**
 * @file replaced_file.cpp
 * @brief Files on the card that are replaced whole: see `replaced_file.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/storage/replaced_file.hpp"

#include "boards/raspberry-pi/storage/card.hpp"
#include "core/concurrency/turn.hpp"
#include "core/text/text_line.hpp"

#include <array>
#include <vector>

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

/**
 * @brief A path with one replacement suffix, if the result fits a TextLine.
 * @param path The file's own path.
 * @param suffix `kNewSuffix` or `kBackupSuffix`.
 * @return The combined path, or an empty line when it is too long.
 */
TextLine SuffixedPath(std::string_view path, std::string_view suffix) {
  TextLine line;
  line << path << suffix;
  return line.View().size() == path.size() + suffix.size() ? line : TextLine{};
}

}  // namespace

TextLine NewFilePath(std::string_view path) { return SuffixedPath(path, kNewSuffix); }

TextLine BackupFilePath(std::string_view path) { return SuffixedPath(path, kBackupSuffix); }

/**
 * @brief Restores a backup left by an earlier replacement, if there is one.
 * @param path The file's own path.
 * @param backup_path Its `.old` path.
 * @return `true` with no backup left, or `false` while recovery is incomplete.
 */
bool RestoreBackup(std::string_view path, const TextLine &backup_path) {
  const Result restored = Rename(backup_path.View(), path);
  if (restored == Result::Ok || restored == Result::NotFound) {
    return true;
  }
  if (restored != Result::Exists) {
    return false;
  }
  // Both names exist only after the new file reached the destination while the
  // backup remained. Removing the destination keeps the previous file in the
  // backup throughout the restore.
  const Result removed = Remove(path);
  return (removed == Result::Ok || removed == Result::NotFound) && Rename(backup_path.View(), path) == Result::Ok;
}

bool PutNewInPlace(std::string_view path) {
  const TextLine new_path = NewFilePath(path);
  const TextLine backup_path = BackupFilePath(path);
  if (new_path.View().empty() || backup_path.View().empty() || !RestoreBackup(path, backup_path)) {
    return false;
  }

  // FatFs cannot rename over a taken name. The old file moves aside rather than
  // disappearing, and it is removed only after the new rename is confirmed.
  const Result aside = Rename(path, backup_path.View());
  if (aside != Result::Ok && aside != Result::NotFound) {
    return false;
  }
  const Result placed = Rename(new_path.View(), path);
  if (placed == Result::Ok) {
    const Result removed = Remove(backup_path.View());
    return removed == Result::Ok || removed == Result::NotFound;
  }
  if (aside == Result::NotFound) {
    return false;
  }

  // An error can leave the new destination in place. Remove it before restoring
  // the old file. If either step fails, the backup remains and takes precedence
  // on the next read.
  const Result removed = Remove(path);
  if (removed == Result::Ok || removed == Result::NotFound) {
    static_cast<void>(Rename(backup_path.View(), path));
  }
  return false;
}

namespace {

/**
 * @brief Reads every recoverable form of a file while the caller holds the shared-files turn.
 * @param path The file's own path.
 * @param buffer Where the recovered bytes go, as many as fit.
 * @return The recovered file's read result, including which name supplied it.
 */
ReplacedRead ReadHeld(std::string_view path, std::span<char> buffer) {
  const TextLine backup_path = BackupFilePath(path);
  if (!backup_path.View().empty()) {
    const ReplacedRead backup = ReadFile(backup_path.View(), buffer);
    if (!backup.absent) {
      return backup;
    }
  }

  ReplacedRead read = ReadFile(path, buffer);
  const TextLine new_path = NewFilePath(path);
  if (!read.opened && !new_path.View().empty()) {
    const bool main_absent = read.absent;
    read = ReadFile(new_path.View(), buffer);
    read.from_new_file = read.opened;
    read.absent = read.absent && main_absent;
  }
  return read;
}

/**
 * @brief Writes and places a whole file while the caller holds the shared-files turn.
 * @param path The destination file's own path.
 * @param bytes The file's complete new contents.
 * @return `true` once the new file has taken the destination, `false` otherwise.
 */
bool WriteHeld(std::string_view path, std::span<const char> bytes) {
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

}  // namespace

ReplacedRead ReadReplaced(std::string_view path, std::span<char> buffer) {
  const Turn turn = Turn::Take(SharedFilesTurn());
  return ReadHeld(path, buffer);
}

bool WriteReplaced(std::string_view path, std::span<const char> bytes) {
  const Turn turn = Turn::Take(SharedFilesTurn());
  return WriteHeld(path, bytes);
}

bool RemoveReplaced(std::string_view path) {
  const TextLine new_path = NewFilePath(path);
  const TextLine backup_path = BackupFilePath(path);
  if (new_path.View().empty() || backup_path.View().empty()) {
    return false;
  }
  const Turn turn = Turn::Take(SharedFilesTurn());
  const std::array names{backup_path.View(), path, new_path.View()};
  for (const std::string_view name : names) {
    const Result removed = Remove(name);
    if (removed != Result::Ok && removed != Result::NotFound) {
      return false;
    }
  }
  return true;
}

Replacement ReplaceIfUnchanged(std::string_view path, const TextChange &change) {
  const Turn turn = Turn::Take(SharedFilesTurn());
  // One byte more than the earlier read, so a file that grew since reads as longer.
  std::vector<char> buffer(change.was.size() + 1);
  const ReplacedRead read = ReadHeld(path, buffer);
  if (!read.opened) {
    return read.absent ? Replacement::kChanged : Replacement::kFailed;
  }
  if (std::string_view{buffer.data(), read.length} != change.was) {
    return Replacement::kChanged;
  }
  return WriteHeld(path, change.becomes) ? Replacement::kReplaced : Replacement::kFailed;
}

}  // namespace prvsly::card
