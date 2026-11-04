/**
 * @file blank_disks.hpp
 * @brief Writes a blank disk image into the card's disks folder, as New Blank
 *        Disk... does for a drive.
 *
 * One writer for every menu that makes a blank disk: the F12 menu
 * (`interface/f12/menu_front.cpp`) calls `MakeBlankDisk()`, and today's menu
 * (`src/port/menu.c`) the C functions at the end of `next_machine.h`. The
 * sizes and names are those of `core/next/next_blanks.hpp`. A big image takes
 * a while to write to the card, so the writer says how far it has come as it
 * goes. Only the emulator's thread calls it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_BLANK_DISKS_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_BLANK_DISKS_HPP_

#include "core/next/next_blanks.hpp"

#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::machine {

/// The most blank disks of one size the disks folder holds side by side:
/// `99`. The first has the table's file name, the next `-2` before its
/// extension, and so on to `-99`; a hundredth is not made.
inline constexpr unsigned kBlankCopies = 99;

/// All of a disk written, in percent: `100`, which `BlankProgress` reports
/// last.
inline constexpr int kBlankDone = 100;

/** @brief How making a blank disk ended. */
enum class BlankOutcome : std::uint8_t {
  /// The image is written whole; its path is in the `path` given. The default.
  Made,
  /// No file could be made: the card's disks folder can't be made or the
  /// file can't be opened in it, the path doesn't fit, or all `kBlankCopies`
  /// names are taken. Nothing is left on the card.
  NotCreated,
  /// The file was made and the card took only part of it, as a full card
  /// does. The file is removed again.
  NotWritten,
};

/**
 * @brief Says how far a blank disk is written.
 * @param context What the caller gave `MakeBlankDisk()`, untouched.
 * @param file The name the image goes by in the disks folder, as
 *        `"blank660-2.sd"`.
 * @param percent How much is written, from `0` to `kBlankDone`; called once
 *        for `0` as the file is open, and for each percent after it that
 *        a chunk of the image completes, `kBlankDone` last.
 */
using BlankProgress = void (*)(void *context, std::string_view file, int percent);

/**
 * @brief Writes a blank disk image of zeros, which NeXTSTEP's BuildDisk (or
 *        Disk.app) labels, into the card's `disks` folder.
 *
 * The folder is made where it isn't there. A name already taken is not
 * written over: the image goes by the next free one (`kBlankCopies`).
 *
 * @param blank The disk: its file name and size (`next::kHardDiskBlanks`,
 *        `next::kFloppyBlanks`).
 * @param path Where the image's path goes with its NUL, as Previous's disk
 *        settings hold it: the card's root, `disks` and the name. Room for
 *        `next::kCardPathBytes` is enough for every name of the tables.
 * @param progress Told how far it is written; none for `nullptr`, the
 *        default of a caller that doesn't care.
 * @param context Handed to @p progress.
 * @return How it ended; @p path is meant to be used for `BlankOutcome::Made`
 *         alone.
 */
[[nodiscard]] BlankOutcome MakeBlankDisk(const next::BlankDisk &blank, std::span<char> path, BlankProgress progress = nullptr,
                                         void *context = nullptr);

}  // namespace prvsly::machine

#endif  // PRVSLY_EMULATOR_PREVIOUS_MACHINE_BLANK_DISKS_HPP_
