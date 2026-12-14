/**
 * @file card_folders.cpp
 * @brief The card's folders, their disk images and their ROMs: see
 *        `card_folders.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/card_folders.hpp"

#include "core/next/next_images.hpp"
#include "core/storage/emmc_runtime.hpp"
#include "core/text/copy_text.hpp"
#include "emulator/previous/machine/machine_rules.hpp"
#include "emulator/previous/machine/next_machine.h"

#include <sys/stat.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string_view>

namespace prvsly::machine {

namespace {

/// What starts a hidden file's name: `'.'`.
constexpr char kHidden = '.';

}  // namespace

CardRows::CardRows(std::string_view folder) {
  std::array<char, FILENAME_MAX> folder_path{};
  if (emmc::medium.images && (folder == "eMMC:" || folder.starts_with("eMMC:/"))) {
    folder.remove_prefix(std::min(folder.size(), std::string_view{"eMMC:/"}.size()));
    m_Root = "SD2:/";
  }
  if (folder.size() >= m_Folder.size() || CardPath(m_Root.empty() ? prvsly_next_card_root() : m_Root, folder, "", folder_path) == 0) {
    return;
  }
  CopyText(folder, m_Folder);
  m_pDirectory = opendir(folder_path.data());
}

CardRows::~CardRows() {
  if (m_pDirectory != nullptr) {
    closedir(m_pDirectory);
  }
}

bool CardRows::Next(CardRow &row) {
  if (m_pDirectory == nullptr) {
    return false;
  }
  while (const dirent *entry = readdir(m_pDirectory)) {
    const std::string_view name{static_cast<const char *>(entry->d_name)};
    std::array<char, FILENAME_MAX> path{};
    if (name.starts_with(kHidden) || CardPath(m_Root.empty() ? prvsly_next_card_root() : m_Root, m_Folder.data(), name, path) == 0) {
      continue;
    }
    struct stat status {};
    if (stat(path.data(), &status) != 0) {
      continue;
    }
    const bool file = S_ISREG(status.st_mode);
    row = {.name = name, .folder = S_ISDIR(status.st_mode), .file = file, .bytes = file ? static_cast<std::uint64_t>(status.st_size) : 0};
    return true;
  }
  return false;
}

bool ReadCardFolder(std::string_view folder, next::CardFolder &out) {
  out.Clear();
  CardRows rows{folder};
  if (!rows.Opened()) {
    return false;
  }
  if (folder.empty() && emmc::medium.images) {
    static_cast<void>(out.Add("eMMC:", true));
  }
  CardRow row;
  while (rows.Next(row)) {
    // The root holds the kernels (`previously-pi4.img`), which go by a disk
    // image's extension: disk images are kept in folders.
    const bool image = row.file && !folder.empty() && next::ImageKindOf(row.name);
    if (row.folder || image) {
      // A row past what the folder holds is left out, as the header says.
      static_cast<void>(out.Add(row.name, row.folder));
    }
  }
  out.Sort();
  return true;
}

bool ReadRomFolder(std::string_view folder, const next::Machine &machine, next::CardFolder &out) {
  return ReadRomFolder(folder, machine, false, out);
}

bool ReadRomFolder(std::string_view folder, const next::Machine &machine, bool dimension, next::CardFolder &out) {
  out.Clear();
  CardRows rows{folder};
  if (!rows.Opened()) {
    return false;
  }
  CardRow row;
  while (rows.Next(row)) {
    const std::optional<RomKind> kind = row.file && next::IsRomName(row.name) ? KindOfRom(row.name, row.bytes) : std::nullopt;
    if (kind && (dimension ? *kind == RomKind::kDimension : RomStarts(*kind, machine))) {
      // A row past what the folder holds is left out, as the header says.
      static_cast<void>(out.Add(row.name, false, RomMachines(*kind)));
    }
  }
  out.Sort();
  return true;
}

}  // namespace prvsly::machine
