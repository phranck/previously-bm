/**
 * @file next_dialog_test.cpp
 * @brief Tests the stable name of each dialog (`next_dialog.hpp`), which the
 *        admin's state and `tests/pi/` read.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_dialog.hpp"

#include "core/testing/check.hpp"

#include <string_view>

namespace {

using prvsly::next::Dialog;
using prvsly::next::DialogName;
using prvsly::test::Check;

/// What the tests report as: `"next dialog"`.
constexpr const char *kName = "next dialog";

}  // namespace

/**
 * @brief Checks every dialog's name.
 * @return The check framework's result.
 */
int main() {
  Check(DialogName(Dialog::Starting) == std::string_view("starting"), kName, "a NeXT that starts is named starting");
  Check(DialogName(Dialog::None) == std::string_view("none"), kName, "a running NeXT has no dialog");
  Check(DialogName(Dialog::NoStartDiskScsi) == std::string_view("no_start_disk_scsi"), kName, "No Start Disk for SCSI is named");
  Check(DialogName(Dialog::NoStartDiskOptical) == std::string_view("no_start_disk_optical"), kName, "the optical dialog is named");
  Check(DialogName(Dialog::NoStartDiskFloppy) == std::string_view("no_start_disk_floppy"), kName, "the floppy dialog is named");
  Check(DialogName(Dialog::SwitchedOff) == std::string_view("switched_off"), kName, "switched off is named");
  Check(DialogName(Dialog::Halted) == std::string_view("halted"), kName, "a halted CPU is named");
  Check(DialogName(Dialog::Stopped) == std::string_view("stopped"), kName, "a general stop is named");
  Check(DialogName(Dialog::FirstStart) == std::string_view("first_start"), kName, "a card's first start is named");
  return prvsly::test::Finish();
}
