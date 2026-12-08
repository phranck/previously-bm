/**
 * @file next_dialog.hpp
 * @brief What waits for a person or for NeXTSTEP to finish starting, and the
 *        stable name each has in the admin's state.
 *
 * The emulator sets it as the NeXT starts, stops and asks for a disk
 * (`SetDialog()` in `emulator/previous/machine/state.hpp`), and the admin
 * reads it with the rest of the NeXT's run (`admin::EmulatorSource::Run()` in
 * `interface/admin-emulator/emulator_source.hpp`), which knows nothing of
 * Previous.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NEXT_NEXT_DIALOG_HPP_
#define PRVSLY_CORE_NEXT_NEXT_DIALOG_HPP_

#include <cstdint>
#include <string_view>

namespace prvsly::next {

/** @brief What currently waits for a person or for NeXTSTEP to finish starting. */
enum class Dialog : std::uint8_t {
  Starting,             ///< A cold reset has occurred and the CPU has not entered its main run yet.
  None,                 ///< No dialog is waiting for a person.
  NoStartDiskScsi,      ///< No SCSI drive holds the selected start disk.
  NoStartDiskOptical,   ///< No optical drive holds the selected start disk.
  NoStartDiskFloppy,    ///< No floppy drive holds the selected start disk.
  SwitchedOff,          ///< The NeXT switched itself off.
  Halted,               ///< The CPU halted.
  Stopped,              ///< Previous stopped for another reason.
  FirstStart,           ///< A card's first start fetches its system before the NeXT starts.
};

/**
 * @brief Gives the stable machine-readable name of a dialog.
 * @param dialog The dialog value.
 * @return Its name, such as `no_start_disk_scsi`, which the admin's state and
 *         `tests/pi/` read; an empty view for an unknown value.
 */
[[nodiscard]] std::string_view DialogName(Dialog dialog);

}  // namespace prvsly::next

#endif  // PRVSLY_CORE_NEXT_NEXT_DIALOG_HPP_
