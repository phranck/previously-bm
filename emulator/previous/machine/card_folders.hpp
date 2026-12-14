/**
 * @file card_folders.hpp
 * @brief The card's folders: each folder's rows as the card holds them, its
 *        folders and disk images as Insert Disk... browses them, and the ROMs
 *        Choose ROM... lists.
 *
 * The Cockpit's chooser reads a folder each time its browser opens one
 * (`core/next/next_browser.hpp`), and the ROMs each time Choose ROM... opens;
 * the emulator's search for ROMs reads the same rows
 * (`rom_settings.cpp`). This header names none of Previous's types. Only the
 * emulator's thread calls it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_CARD_FOLDERS_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_CARD_FOLDERS_HPP_

#include "core/next/next_choices.hpp"
#include "core/next/next_folder.hpp"

#include <dirent.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <string_view>

namespace prvsly::machine {

/** @brief One row of a folder on the card, as `CardRows` reads it. */
struct CardRow {
  /// Its name, without its folder; valid until the next row is read. Empty
  /// by default.
  std::string_view name{};
  bool folder = false;      ///< Whether it is a folder; `false` by default.
  bool file = false;        ///< Whether it is a regular file; `false` by default.
  std::uint64_t bytes = 0;  ///< A regular file's size in bytes; `0` by default and for anything else.
};

/**
 * @brief The rows of a folder on the card, one after another, as the card
 *        gives them.
 *
 * It leaves out every name that starts with `.`, as the card's hidden files
 * do, every row whose path doesn't fit, and every row that can't be looked
 * at, such as a link to nothing. It holds the folder open while it lives, so
 * it is neither copied nor moved.
 */
class CardRows {
public:
  /**
   * @brief Opens a folder on the card.
   * @param folder The folder, from the card's root (`prvsly_next_card_root()`),
   *        its names separated by `/`: `""` for the root.
   */
  explicit CardRows(std::string_view folder);
  CardRows(const CardRows &) = delete;
  CardRows &operator=(const CardRows &) = delete;
  CardRows(CardRows &&) = delete;
  CardRows &operator=(CardRows &&) = delete;
  /** @brief Closes the folder. */
  ~CardRows();

  /**
   * @brief Whether the folder could be opened.
   * @return `false` where it isn't there, can't be opened, or its path doesn't
   *         fit; it then has no rows.
   */
  [[nodiscard]] bool Opened() const { return m_pDirectory != nullptr; }

  /**
   * @brief Reads the next row.
   * @param row Where it goes.
   * @return `true` once a row is read; `false` after the last.
   */
  bool Next(CardRow &row);

private:
  std::string_view m_Root{};  ///< Optional SD2 root of the eMMC image browser.
  std::array<char, FILENAME_MAX> m_Folder{};  ///< The folder from the card's root, with its NUL; empty at the start.
  DIR *m_pDirectory = nullptr;                ///< The folder open; none where it could not be opened.
};

/**
 * @brief Reads a folder on the card.
 *
 * It lists the folders and, in a folder below the root, the regular files
 * whose names are a disk image's (`next::ImageKindOf()`); the root lists
 * folders alone, as the kernels in it go by a disk image's extension. It
 * leaves out every name that starts with
 * `.`, as the card's hidden files do, and sorts them (`CardFolder::Sort()`).
 * Rows past what a `next::CardFolder` holds are left out.
 *
 * @param folder The folder, from the card's root (`prvsly_next_card_root()`),
 *        its names separated by `/`: `""` for the root, `"disks/nextstep"`
 *        for one in another.
 * @param out Where its rows go; emptied first.
 * @return `true` once it is read; `false` where it can't be opened, or its
 *         path doesn't fit, and then @p out is empty.
 */
bool ReadCardFolder(std::string_view folder, next::CardFolder &out);

/**
 * @brief Reads the ROMs in a folder on the card that start a machine, as
 *        Choose ROM... lists them.
 *
 * It lists the regular files whose names are a ROM's (`next::IsRomName()`), whose
 * size is one (`KindOfRom()`) and whose kind starts the machine
 * (`RomStarts()`), each with the machines its kind starts beside it
 * (`RomMachines()`), and sorts them (`CardFolder::Sort()`). Rows past what a
 * `next::CardFolder` holds are left out.
 *
 * @param folder The folder, from the card's root: `next::kRomsFolder` for
 *        Choose ROM....
 * @param machine The machine the ROMs are to start: the one the Machine
 *        panel has chosen.
 * @param out Where its ROMs go; emptied first.
 * @return `true` once it is read; `false` where it can't be opened, and then
 *         @p out is empty.
 */
bool ReadRomFolder(std::string_view folder, const next::Machine &machine, next::CardFolder &out);

/**
 * @brief Reads either a machine's ROMs or only the NeXTdimension's.
 * @param folder The folder, from the card's root.
 * @param machine The machine the Machine panel has chosen.
 * @param dimension `true` to list only `RomKind::kDimension`, `false` for the
 *        machine's ROMs as above.
 * @param out Where its ROMs go; emptied first.
 * @return `true` once it is read; `false` where it can't be opened.
 */
bool ReadRomFolder(std::string_view folder, const next::Machine &machine, bool dimension, next::CardFolder &out);

}  // namespace prvsly::machine

#endif  // PRVSLY_EMULATOR_PREVIOUS_MACHINE_CARD_FOLDERS_HPP_
