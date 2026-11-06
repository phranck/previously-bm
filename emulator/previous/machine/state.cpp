/**
 * @file state.cpp
 * @brief The dialog the NeXT is waiting in: see `state.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/state.hpp"

#include <atomic>

namespace prvsly::machine {

namespace {

/// The current dialog; the emulator's thread writes it and the admin reads it.
std::atomic<Dialog> s_Dialog{Dialog::Starting};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one live dialog, see above

}  // namespace

Dialog DialogOf(prvsly_start_disk disk) {
  switch (disk) {
    case PRVSLY_START_DISK_SCSI:
      return Dialog::NoStartDiskScsi;
    case PRVSLY_START_DISK_OPTICAL:
      return Dialog::NoStartDiskOptical;
    case PRVSLY_START_DISK_FLOPPY:
      return Dialog::NoStartDiskFloppy;
  }
  return Dialog::Stopped;
}

Dialog CurrentDialog() { return s_Dialog.load(std::memory_order_relaxed); }

void NoteStartDiskCheck() { SetDialog(Dialog::Starting); }

void SetDialog(Dialog dialog) { s_Dialog.store(dialog, std::memory_order_relaxed); }

std::string_view DialogName(Dialog dialog) {
  switch (dialog) {
    case Dialog::Starting:
      return "starting";
    case Dialog::None:
      return "none";
    case Dialog::NoStartDiskScsi:
      return "no_start_disk_scsi";
    case Dialog::NoStartDiskOptical:
      return "no_start_disk_optical";
    case Dialog::NoStartDiskFloppy:
      return "no_start_disk_floppy";
    case Dialog::SwitchedOff:
      return "switched_off";
    case Dialog::Halted:
      return "halted";
    case Dialog::Stopped:
      return "stopped";
  }
  return {};
}

}  // namespace prvsly::machine
