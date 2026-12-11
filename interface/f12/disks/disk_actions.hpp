/**
 * @file disk_actions.hpp
 * @brief What the Control Board's Insert Disk... and New Blank Disk... do with the
 *        card: a disk image the browser chose, or a blank disk made in the
 *        card's disks folder, put into the drive the Disks panel shows.
 *
 * The menu's turn (`interface/f12/front/menu_front.cpp`) calls them for
 * Insert and Create. How a disk goes into a drive, and what the drive and the
 * start device then are, is `InsertDisk()`'s (`interface/f12/menu_settings.hpp`);
 * how a blank disk is written is `machine::MakeBlankDisk()`'s
 * (`emulator/previous/machine/blank_disks.hpp`). The log hears of a disk that
 * could not be had. Only the emulator's thread calls them.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_DISKS_DISK_ACTIONS_HPP_
#define PRVSLY_INTERFACE_F12_DISKS_DISK_ACTIONS_HPP_

#include "core/next/next_blanks.hpp"
#include "core/next/next_browser.hpp"
#include "emulator/previous/machine/blank_disks.hpp"
#include "emulator/previous/machine/next_settings.hpp"
#include "interface/f12/menu_values.hpp"

namespace prvsly::f12 {

/**
 * @brief Puts the disk image Insert Disk...'s browser has chosen into the
 *        drive the Disks panel shows, as Insert does. The log hears of one
 *        that could not be put in: none chosen, a path that doesn't fit, or a
 *        file no disk image goes by.
 * @param browser The browser, whose chosen image's path from the card's root
 *        (`next::CardBrowser::ImagePath()`) is put on the card
 *        (`prvsly_next_card_path()`).
 * @param values The values, whose list chooses the drive.
 * @param drives The drives as the menu has them, which it writes back as it
 *        closes; left as they were where the disk is not put in.
 */
void InsertChosenDisk(const next::CardBrowser &browser, MenuValues &values, machine::Drives &drives);

/**
 * @brief Makes a blank disk in the card's disks folder, as Create in New Blank
 *        Disk...'s panel does, and puts it into the drive the Disks panel
 *        shows. The log hears of one that could not be made, of one the card
 *        took only part of, and of one that could not be put in.
 * @param blank The disk: its file name and size, the list's choice.
 * @param values The values, whose list chooses the drive.
 * @param drives The drives as the menu has them; left as they were where the
 *        disk is not made.
 * @param progress Told how far it is written, as `machine::MakeBlankDisk()`
 *        tells it; none for `nullptr`, the default.
 * @param context Handed to @p progress; `nullptr`, the default, for none.
 */
void CreateBlankDisk(const next::BlankDisk &blank, MenuValues &values, machine::Drives &drives,
                     machine::BlankProgress progress = nullptr, void *context = nullptr);

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_DISKS_DISK_ACTIONS_HPP_
