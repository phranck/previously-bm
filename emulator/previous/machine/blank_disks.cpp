/**
 * @file blank_disks.cpp
 * @brief Writes a blank disk image into the card's disks folder: see
 *        `blank_disks.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/blank_disks.hpp"

#include "core/next/next_folder.hpp"
#include "core/storage/emmc_runtime.hpp"
#include "core/storage/open_file.hpp"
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
/// progress more often and writes slower, a larger one holds the Cockpit's
/// loop off longer.
constexpr std::size_t kChunkBytes = std::size_t{256} * 1024U;
/// What a chunk holds: zeros.
constexpr std::array<std::byte, kChunkBytes> kZeros{};
/// The permissions of the disks folder made: `0777`, which the process's
/// umask narrows.
constexpr mode_t kFolderMode = 0777;
/// The file name's extension starts at its last: `'.'`.
constexpr char kExtensionDot = '.';
/// What goes between a file's name and the copy's number: `'-'`.
constexpr char kCopyMark = '-';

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

/** @brief Who is told how far a blank disk is written. */
struct Writing {
  std::string_view name{};              ///< The name the disk goes by; empty by default.
  BlankProgress progress = nullptr;     ///< Told how far; none by default.
  void *context = nullptr;              ///< Handed to `progress`; none by default.
};

/**
 * @brief Writes zeros to a file.
 * @param file The file, open for writing.
 * @param writing Who hears of it.
 * @param total The bytes to write.
 * @return `true` once all are written; `false` where the card took fewer.
 */
bool WriteZeros(OpenFile &file, const Writing &writing, std::uint64_t total) {
  std::uint64_t done = 0;
  int reported = 0;
  while (done < total) {
    const auto chunk = static_cast<std::size_t>(std::min<std::uint64_t>(total - done, kZeros.size()));
    if (!file.Write(std::span{kZeros}.first(chunk))) {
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
  const std::string_view root = emmc::medium.images ? "SD2:/" : prvsly_next_card_root();
  std::array<char, next::kCardPathBytes> folder{};
  if (CardPath(root, next::kDisksFolder, "", folder) == 0) {
    return BlankOutcome::NotCreated;
  }
  static_cast<void>(mkdir(folder.data(), kFolderMode));
  const std::size_t length = FreePath(root, blank, path);
  if (length == 0) {
    return BlankOutcome::NotCreated;
  }
  OpenFile file(path.data(), FileUse::Write);
  if (!file.IsOpen()) {
    return BlankOutcome::NotCreated;
  }
  const Writing writing{.name = next::FileNameOf({path.data(), length}), .progress = progress, .context = context};
  if (progress != nullptr) {
    progress(context, writing.name, 0);
  }
  const bool whole = WriteZeros(file, writing, blank.bytes);
  if (!file.Close() || !whole) {
    static_cast<void>(std::remove(path.data()));
    return BlankOutcome::NotWritten;
  }
  return BlankOutcome::Made;
}

}  // namespace prvsly::machine
