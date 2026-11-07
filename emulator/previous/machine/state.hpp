/**
 * @file state.hpp
 * @brief The dialog the NeXT is waiting in, readable without a screenshot.
 *
 * The front end owns the value and changes it only on the emulator's thread.
 * The admin reads it as structured data instead of inferring it from pixels.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_STATE_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_STATE_HPP_

#include "emulator/previous/machine/front_calls.h"

#include <string_view>

namespace prvsly::machine {

/** @brief What currently waits for a person or for NeXTSTEP to finish starting. */
enum class Dialog {
  Starting,             ///< A cold reset has occurred and the CPU has not entered its main run yet.
  None,                 ///< No dialog is waiting for a person.
  NoStartDiskScsi,      ///< No SCSI drive holds the selected start disk.
  NoStartDiskOptical,   ///< No optical drive holds the selected start disk.
  NoStartDiskFloppy,    ///< No floppy drive holds the selected start disk.
  SwitchedOff,          ///< The NeXT switched itself off.
  Halted,               ///< The CPU halted.
  Stopped,              ///< Previous stopped for another reason.
};

/**
 * @brief Maps the disk kind used by the existing start-disk check.
 * @param disk The kind reported by `MissingStartDisk()`.
 * @return The matching dialog value.
 */
[[nodiscard]] Dialog DialogOf(prvsly_start_disk disk);

/**
 * @brief Returns the current dialog, which the emulator's thread writes and the admin reads atomically.
 * @return The dialog value; `Dialog::Starting` after a cold reset and before the CPU's main run.
 */
[[nodiscard]] Dialog CurrentDialog();

/**
 * @brief Marks a start-disk check after a cold reset and before the CPU's main run.
 *
 * A missing-disk dialog may replace this state while the check waits. Leaving
 * the check returns to it until the CPU enters its main run.
 */
void NoteStartDiskCheck();

/**
 * @brief Changes the current dialog on the emulator's thread.
 * @param dialog The new dialog value.
 */
void SetDialog(Dialog dialog);

/**
 * @brief Gives the stable machine-readable name of a dialog.
 * @param dialog The dialog value.
 * @return Its name, such as `no_start_disk_scsi`; an empty view for an unknown value.
 */
[[nodiscard]] std::string_view DialogName(Dialog dialog);

}  // namespace prvsly::machine

#endif  // PRVSLY_EMULATOR_PREVIOUS_MACHINE_STATE_HPP_
