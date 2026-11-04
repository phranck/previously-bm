/**
 * @file card_folders.hpp
 * @brief The card's folders as Insert Disk... browses them: each folder's
 *        folders and disk images.
 *
 * The F12 menu's chooser reads a folder each time its browser opens one
 * (`core/next/next_browser.hpp`). This header names none of Previous's
 * types. Only the emulator's thread calls it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_CARD_FOLDERS_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_CARD_FOLDERS_HPP_

#include "core/next/next_folder.hpp"

#include <string_view>

namespace prvsly::machine {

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

}  // namespace prvsly::machine

#endif  // PRVSLY_EMULATOR_PREVIOUS_MACHINE_CARD_FOLDERS_HPP_
