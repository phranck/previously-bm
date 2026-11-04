/**
 * @file card_folders.cpp
 * @brief The card's folders as Insert Disk... browses them: see
 *        `card_folders.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/card_folders.hpp"

#include "core/next/next_images.hpp"
#include "emulator/previous/machine/machine_rules.hpp"
#include "emulator/previous/machine/next_machine.h"

#include <dirent.h>
#include <sys/stat.h>

#include <array>
#include <cstdio>
#include <optional>
#include <string_view>

namespace prvsly::machine {

namespace {

/// What starts a hidden file's name: `'.'`.
constexpr char kHidden = '.';

/**
 * @brief Whether a row of a folder is listed, and whether it is a folder.
 * @param folder The folder, from the card's root.
 * @param name The row's name.
 * @return `true` for a folder, `false` for a disk image; none for anything
 *         else, and for a row whose path doesn't fit or can't be looked at.
 */
std::optional<bool> Listed(std::string_view folder, std::string_view name) {
  std::array<char, FILENAME_MAX> path{};
  if (CardPath(prvsly_next_card_root(), folder, name, path) == 0) {
    return std::nullopt;
  }
  struct stat status {};
  if (stat(path.data(), &status) != 0) {
    return std::nullopt;
  }
  if (S_ISDIR(status.st_mode)) {
    return true;
  }
  // The root holds the kernels (`previously-pi4.img`), which go by a disk
  // image's extension: disk images are kept in folders.
  if (S_ISREG(status.st_mode) && !folder.empty() && next::ImageKindOf(name)) {
    return false;
  }
  return std::nullopt;
}

}  // namespace

bool ReadCardFolder(std::string_view folder, next::CardFolder &out) {
  out.Clear();
  std::array<char, FILENAME_MAX> folder_path{};
  if (CardPath(prvsly_next_card_root(), folder, "", folder_path) == 0) {
    return false;
  }
  DIR *directory = opendir(folder_path.data());
  if (directory == nullptr) {
    return false;
  }
  while (const dirent *entry = readdir(directory)) {
    const std::string_view name{static_cast<const char *>(entry->d_name)};
    if (name.starts_with(kHidden)) {
      continue;
    }
    if (const std::optional<bool> is_folder = Listed(folder, name)) {
      // A row past what the folder holds is left out, as the header says.
      static_cast<void>(out.Add(name, *is_folder));
    }
  }
  closedir(directory);
  out.Sort();
  return true;
}

}  // namespace prvsly::machine
