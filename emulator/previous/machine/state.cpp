/**
 * @file state.cpp
 * @brief The dialog the NeXT is waiting in, whether the F12 menu shows, and
 *        the latest reading of the speed's counters: see `state.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/state.hpp"

#include "core/concurrency/seqlock.hpp"

#include <atomic>

namespace prvsly::machine {

namespace {

/// The current dialog; the emulator's thread writes it and the admin reads it.
std::atomic<Dialog> s_Dialog{Dialog::Starting};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one live dialog, see above
/// Whether the F12 menu shows; the emulator's thread writes it and the admin
/// reads it. `false` at the start.
std::atomic<bool> s_MenuShown{false};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one F12 menu's, see above
/// The latest speed reading; the emulator's thread publishes it and the
/// admin reads it.
Seqlock<SpeedReading> s_Speed;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one NeXT's, see above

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

void SetMenuShown(bool shown) { s_MenuShown.store(shown, std::memory_order_relaxed); }

bool MenuShown() { return s_MenuShown.load(std::memory_order_relaxed); }

void PublishSpeed(const SpeedReading &reading) { s_Speed.Publish(reading); }

std::optional<SpeedReading> LatestSpeed() { return s_Speed.Read(); }

}  // namespace prvsly::machine
