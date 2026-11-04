/**
 * @file replaced_file.hpp
 * @brief A small file on the card that is replaced whole, so a power cut leaves the old content or the new, never none.
 *
 * FatFs renames only onto a name that is not taken, so replacing a file is
 * three steps: write the content to the file's path with `".new"` after it,
 * remove the old file, rename the new one onto it. A Pi that loses its power
 * between the last two has no file at its path but a whole `".new"` one, which
 * `ReadReplaced()` reads. The settings file, the admin's password file and its
 * start count are kept this way.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_REPLACED_FILE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_REPLACED_FILE_HPP_

#include "core/text/text_line.hpp"

#include <cstddef>
#include <span>
#include <string_view>

namespace prvsly::card {

/// What the new file is called while it is written, after the file's own path: `".new"`, so `/previously.cfg` is written as `/previously.cfg.new` first.
inline constexpr std::string_view kNewSuffix = ".new";

/** @brief What `ReadReplaced()` found. */
struct ReplacedRead {
  /// The bytes read, from `0` to the buffer's size; `0`, the default, if no file could be opened or read.
  std::size_t length = 0;
  /// Whether a file could be opened, the file itself or the new one; `false` by default.
  bool opened = false;
  /// Whether the file holds more than the buffer took; `false` by default.
  bool truncated = false;
  /// Whether the bytes are those of the new file, because the file itself is missing; `false` by default.
  bool from_new_file = false;
  /// Whether neither the file nor the new file exists, as the card answered it, so a file that is there but cannot be opened is not absent; with `opened` it is never `true`; `false` by default.
  bool absent = false;
};

/**
 * @brief The path of a file's new file.
 * @param path The file's path on the card, from its root.
 * @return @p path with `kNewSuffix` after it; an empty line if that is longer than a `TextLine` holds, `255` characters.
 */
[[nodiscard]] TextLine NewFilePath(std::string_view path);

/**
 * @brief Puts a file's new file in the file's place: removes the file, then renames the new file onto it.
 *
 * A Pi that loses its power between the two steps has no file at its path but a whole new file, which `ReadReplaced()` reads. A kernel keeps its old file aside instead (`admin::PutKernelInPlace()`), since the firmware, not `ReadReplaced()`, reads it.
 *
 * @param path The file's path on the card, from its root; its new file, @p path with `kNewSuffix`, is written and closed.
 * @return `true` once the new file has the file's path; `false` if the path is too long or the card refused a step. A file that was not there is no failure.
 */
[[nodiscard]] bool PutNewInPlace(std::string_view path);

/**
 * @brief Reads a file that is replaced whole.
 * @param path The file's path on the card, from its root.
 * @param buffer Where its bytes go, as many as fit.
 * @return What was read. The file itself is read if it opens; otherwise the new file, which a cut-off `WriteReplaced()` leaves; a read that fails counts as `0` bytes of an opened file.
 */
[[nodiscard]] ReplacedRead ReadReplaced(std::string_view path, std::span<char> buffer);

/**
 * @brief Replaces a file with new content.
 * @param path The file's path on the card, from its root. With `kNewSuffix` it must fit a `TextLine`, `255` characters.
 * @param bytes The content, any size the card holds; none is an empty file.
 * @return `true` once the new content is in place; `false` if the path is too long, or the card refused a step. A new file that cannot be written whole is removed and the old file stays.
 */
[[nodiscard]] bool WriteReplaced(std::string_view path, std::span<const char> bytes);

}  // namespace prvsly::card

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_REPLACED_FILE_HPP_
