/**
 * @file blank_disks.cpp
 * @brief Writes a blank disk image into the card's disks folder: see
 *        `blank_disks.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/blank_disks.hpp"

#include "core/memory/span_at.hpp"
#include "core/next/next_folder.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/machine_rules.hpp"
#include "emulator/previous/machine/next_machine.h"

#include <sys/stat.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string_view>

namespace prvsly::machine {

namespace {

/// The bytes written at a time: `262144`, 256 KiB. A smaller chunk reports
/// progress more often and writes slower, a larger one holds the menu's loop
/// off longer.
constexpr std::size_t kChunkBytes = std::size_t{256} * 1024U;
/// What a chunk holds: zeros.
constexpr std::array<char, kChunkBytes> kZeros{};
/// The permissions of the disks folder made: `0777`, which the process's
/// umask narrows.
constexpr mode_t kFolderMode = 0777;
/// The file name's extension starts at its last: `'.'`.
constexpr char kExtensionDot = '.';
/// What goes between a file's name and the copy's number: `'-'`.
constexpr char kCopyMark = '-';
/// The mode a blank disk's file is opened in: written whole, from its start.
constexpr const char *kWriteMode = "wb";

/**
 * @brief The name a copy of a blank disk goes by.
 * @param blank The disk.
 * @param copy The copy, from `1`: `1` is the table's file name, `2` the name
 *        with `-2` before its extension.
 * @return The name.
 */
TextLine NameOfCopy(const next::BlankDisk &blank, unsigned copy) {
  TextLine name;
  if (copy == 1) {
    return name << blank.file;
  }
  const std::size_t dot = blank.file.rfind(kExtensionDot);
  const std::size_t stem = dot == std::string_view::npos ? blank.file.size() : dot;
  return name << blank.file.substr(0, stem) << kCopyMark << copy << blank.file.substr(stem);
}

/**
 * @brief Finds the first name of a blank disk no file in the disks folder has.
 * @param root The card's root.
 * @param blank The disk.
 * @param path Where the free file's path goes.
 * @return The length of the path; none where every name is taken or the path
 *         doesn't fit.
 */
std::size_t FreePath(std::string_view root, const next::BlankDisk &blank, std::span<char> path) {
  for (unsigned copy = 1; copy <= kBlankCopies; ++copy) {
    const TextLine name = NameOfCopy(blank, copy);
    const std::size_t length = CardPath(root, next::kDisksFolder, name.View(), path);
    struct stat status {};
    if (length == 0) {
      return 0;
    }
    if (stat(path.data(), &status) != 0) {
      return length;
    }
  }
  return 0;
}

/**
 * @brief How much of a disk is written, in whole percent.
 * @param done The bytes written.
 * @param total The bytes the disk takes; `0` counts as written.
 * @return From `0` to `kBlankDone`.
 */
int PercentWritten(std::uint64_t done, std::uint64_t total) {
  return total == 0 ? kBlankDone : static_cast<int>(done * static_cast<std::uint64_t>(kBlankDone) / total);
}

/** @brief Where a blank disk is written, and who is told how far. */
struct Writing {
  std::FILE *file = nullptr;            ///< The open file; none by default.
  std::string_view name{};              ///< The name it goes by; empty by default.
  BlankProgress progress = nullptr;     ///< Told how far; none by default.
  void *context = nullptr;              ///< Handed to `progress`; none by default.
};

/**
 * @brief Writes zeros to a file.
 * @param writing The file and who hears of it.
 * @param total The bytes to write.
 * @return `true` once all are written; `false` where the card took fewer.
 */
bool WriteZeros(const Writing &writing, std::uint64_t total) {
  std::uint64_t done = 0;
  int reported = 0;
  while (done < total) {
    const auto chunk = static_cast<std::size_t>(std::min<std::uint64_t>(total - done, kZeros.size()));
    if (std::fwrite(kZeros.data(), 1, chunk, writing.file) != chunk) {
      return false;
    }
    done += chunk;
    const int percent = PercentWritten(done, total);
    if (percent > reported && writing.progress != nullptr) {
      writing.progress(writing.context, writing.name, percent);
    }
    reported = std::max(reported, percent);
  }
  return true;
}

}  // namespace

BlankOutcome MakeBlankDisk(const next::BlankDisk &blank, std::span<char> path, BlankProgress progress, void *context) {
  const std::string_view root = prvsly_next_card_root();
  std::array<char, next::kCardPathBytes> folder{};
  if (CardPath(root, next::kDisksFolder, "", folder) == 0) {
    return BlankOutcome::NotCreated;
  }
  static_cast<void>(mkdir(folder.data(), kFolderMode));
  const std::size_t length = FreePath(root, blank, path);
  if (length == 0) {
    return BlankOutcome::NotCreated;
  }
  Writing writing{.file = std::fopen(path.data(), kWriteMode), .progress = progress, .context = context};
  if (writing.file == nullptr) {
    return BlankOutcome::NotCreated;
  }
  // The name is what follows the path's last separator.
  const std::string_view written{path.data(), length};
  writing.name = written.substr(written.rfind(next::kPathSeparator) + 1);
  if (progress != nullptr) {
    progress(context, writing.name, 0);
  }
  const bool whole = WriteZeros(writing, blank.bytes);
  if (std::fclose(writing.file) != 0 || !whole) {  // NOLINT(cppcoreguidelines-owning-memory): stdio's FILE, opened above and closed once here
    static_cast<void>(std::remove(path.data()));
    return BlankOutcome::NotWritten;
  }
  return BlankOutcome::Made;
}

}  // namespace prvsly::machine

namespace {

/** @brief The C caller's progress function, handed to `MakeBlankDisk()` as its context. */
struct CProgress {
  prvsly_blank_progress report = nullptr;  ///< The function; none by default.
};

/**
 * @brief Passes a blank disk's progress on to the C caller.
 * @param context The `CProgress`.
 * @param file The name of the image.
 * @param percent How much is written.
 */
void ReportToC(void *context, std::string_view file, int percent) {
  if (const prvsly_blank_progress report = static_cast<const CProgress *>(context)->report) {
    prvsly::TextLine name;
    name << file;
    report(name.CString(), percent);
  }
}

/**
 * @brief The blank disks a C caller asks for.
 * @param floppies `PRVSLY_BLANK_FLOPPIES` for the floppies; any other value for
 *        the hard disks.
 * @return Their table.
 */
std::span<const prvsly::next::BlankDisk> BlanksFor(int floppies) {
  return prvsly::next::BlanksOf(floppies == PRVSLY_BLANK_FLOPPIES ? prvsly::next::BlankKind::Floppy
                                                                  : prvsly::next::BlankKind::HardDisk);
}

}  // namespace

extern "C" {

const char *prvsly_next_blank_name(int floppies, unsigned index) {  // NOLINT(bugprone-easily-swappable-parameters): the C API's kind of disk, then its place in the list
  const std::span<const prvsly::next::BlankDisk> blanks = BlanksFor(floppies);
  return index < blanks.size() ? prvsly::At(blanks, index).name.data() : nullptr;
}

int prvsly_next_make_blank(int floppies, unsigned index, char *path, unsigned size, prvsly_blank_progress progress) {  // NOLINT(bugprone-easily-swappable-parameters): the C API's kind of disk, then its place in the list
  const std::span<const prvsly::next::BlankDisk> blanks = BlanksFor(floppies);
  if (index >= blanks.size()) {
    return PRVSLY_BLANK_NOT_CREATED;
  }
  CProgress caller{.report = progress};
  switch (prvsly::machine::MakeBlankDisk(prvsly::At(blanks, index), std::span{path, size}, ReportToC, &caller)) {
    case prvsly::machine::BlankOutcome::Made:
      return PRVSLY_BLANK_MADE;
    case prvsly::machine::BlankOutcome::NotWritten:
      return PRVSLY_BLANK_NOT_WRITTEN;
    case prvsly::machine::BlankOutcome::NotCreated:
      break;
  }
  return PRVSLY_BLANK_NOT_CREATED;
}

}  // extern "C"
