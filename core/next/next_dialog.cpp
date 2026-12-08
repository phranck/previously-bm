/**
 * @file next_dialog.cpp
 * @brief The stable name of each dialog: see `next_dialog.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_dialog.hpp"

namespace prvsly::next {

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
    case Dialog::FirstStart:
      return "first_start";
  }
  return {};
}

}  // namespace prvsly::next
