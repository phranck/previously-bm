/**
 * @file replaced_file.hpp
 * @brief A small file on the card that is replaced whole, so a failure or power cut leaves the old content or the new, never neither.
 *
 * FatFs renames only onto a name that is not taken. A whole new file is written
 * to the path with `".new"`, then the old file moves to `".old"`, the new one
 * takes the destination, and the backup is removed last. `ReadReplaced()` gives
 * a remaining backup precedence, then the destination, then the new file. The
 * settings file, the admin's password file and its start count use this rule.
 *
 * Every public read, write, removal or conditional replacement holds the turn at the
 * files both the admin and the emulator write (`SharedFilesTurn()` in
 * `core/storage/shared_files.hpp`) for its whole sequence. A caller that holds
 * the turn itself calls none of them, since the turn is not taken twice.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_REPLACED_FILE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_REPLACED_FILE_HPP_

#include "core/storage/shared_files.hpp"
#include "core/text/text_line.hpp"

#include <cstddef>
#include <span>
#include <string_view>

namespace prvsly::card {

/// What the new file is called while it is written, after the file's own path: `".new"`, so `/previously.cfg` is written as `/previously.cfg.new` first.
inline constexpr std::string_view kNewSuffix = ".new";

/// What the old file is called during replacement, after the file's own path: `".old"`. It remains for recovery until the new rename is confirmed.
inline constexpr std::string_view kBackupSuffix = ".old";

/** @brief What `ReadReplaced()` found. */
struct ReplacedRead {
  /// The bytes read, from `0` to the buffer's size; `0`, the default, if no file could be opened or read.
  std::size_t length = 0;
  /// Whether a file could be opened, the backup, the file itself or the new one; `false` by default.
  bool opened = false;
  /// Whether the file holds more than the buffer took; `false` by default.
  bool truncated = false;
  /// Whether the bytes are those of the new file because the destination and backup are missing; `false` by default.
  bool from_new_file = false;
  /// Whether neither the backup, the file nor the new file exists, as the card answered it, so a file that is there but cannot be opened is not absent; with `opened` it is never `true`; `false` by default.
  bool absent = false;
};

/**
 * @brief The path of a file's new file.
 * @param path The file's path on the card, from its root.
 * @return @p path with `kNewSuffix` after it; an empty line if that is longer than a `TextLine` holds, `255` characters.
 */
[[nodiscard]] TextLine NewFilePath(std::string_view path);

/**
 * @brief The path of a file's backup during replacement.
 * @param path The file's path on the card, from its root.
 * @return @p path with `kBackupSuffix` after it; an empty line if that is longer than a `TextLine` holds, `255` characters.
 */
[[nodiscard]] TextLine BackupFilePath(std::string_view path);

/**
 * @brief Puts a file's new file in the file's place through a recoverable backup.
 *
 * Any backup from an earlier interrupted replacement is restored first. The old
 * file then moves to `kBackupSuffix`, the new file takes the destination, and
 * the backup is removed last. A failed new rename removes a possible new
 * destination and restores the backup. If rollback fails, the remaining backup
 * still gives the old file precedence on the next read.
 *
 * @param path The file's path on the card, from its root; its new file, @p path with `kNewSuffix`, is written and closed.
 * @return `true` once the new file has the file's path and no backup remains; `false` if a path is too long or the card refused a step. A file that was not there needs no backup.
 */
[[nodiscard]] bool PutNewInPlace(std::string_view path);

/**
 * @brief Reads a file that is replaced whole, recovering every intermediate state.
 * @param path The file's path on the card, from its root.
 * @param buffer Where its bytes go, as many as fit.
 * @return What was read. The backup has first precedence, the destination second and the new file third. A read that fails counts as `0` bytes of an opened file.
 */
[[nodiscard]] ReplacedRead ReadReplaced(std::string_view path, std::span<char> buffer);

/**
 * @brief Replaces a file with new content.
 * @param path The file's path on the card, from its root. With `kNewSuffix` and `kBackupSuffix` it must fit a `TextLine`, `255` characters.
 * @param bytes The content, any size the card holds; none is an empty file.
 * @return `true` once the new content is in place and the backup is gone; `false` if a path is too long, or the card refused a step. A new file that cannot be written whole is removed and the old file stays.
 */
[[nodiscard]] bool WriteReplaced(std::string_view path, std::span<const char> bytes);

/**
 * @brief Removes a file that is replaced whole, under every name a replacement leaves, holding the turn at the shared files for the whole sequence.
 *
 * The backup goes first, since `ReadReplaced()` reads it first, then the file, then its new file. A removal that stops part way leaves the names it did not reach, and `ReadReplaced()` still reads them.
 *
 * @param path The file's path on the card, from its root. With `kNewSuffix` and `kBackupSuffix` it must fit a `TextLine`, `255` characters.
 * @return `true` once none of the three names exists, also where none existed; `false` if a path is too long or the card refused a removal.
 */
[[nodiscard]] bool RemoveReplaced(std::string_view path);

/**
 * @brief Replaces a file with new content only where it still holds what the caller read from it, holding the turn across the comparison and the write.
 *
 * A caller that read a file, worked out new content from it and writes that back would otherwise write over whatever the other side wrote in between.
 *
 * @param path The file's path on the card, from its root, as `WriteReplaced()` takes it.
 * @param change The file's content as the caller read it through `ReadReplaced()`, and the new content.
 * @return `Replacement::kReplaced` once the new content is in place; `kChanged` where the file now holds anything other than what the caller read, or is gone, and is left as it is; `kFailed` where it cannot be read or the new content cannot be written, as `WriteReplaced()` fails.
 */
[[nodiscard]] Replacement ReplaceIfUnchanged(std::string_view path, const TextChange &change);

}  // namespace prvsly::card

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_REPLACED_FILE_HPP_
