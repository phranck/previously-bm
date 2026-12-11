/**
 * @file state.cpp
 * @brief Where the NeXT's run is, the dialog it waits in and what NeXTSTEP
 *        shows, its settings and display, whether the Control Board shows, the
 *        notifications posted, and the latest reading of the speed's counters: see `state.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/state.hpp"

#include "core/concurrency/seqlock.hpp"

#include <atomic>

namespace prvsly::machine {

namespace {

/// The NeXT's run as the emulator's thread has it now, which only that
/// thread touches; as `NextRun` has it by default at the start.
NextRun s_RunNow;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one NeXT's, see above
/// The NeXT's run as the emulator's thread last published it, which the
/// admin reads.
Seqlock<NextRun> s_PublishedRun;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one NeXT's, see above
/// The NeXT's settings and display as the emulator's thread last published
/// them, which the admin reads.
Seqlock<SettingsReading> s_Settings;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one NeXT's, see above
/// Whether the Control Board shows; the emulator's thread writes it and the admin
/// reads it. `false` at the start.
std::atomic<bool> s_MenuShown{false};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one Control Board's, see above
/// The admin's notifications posted (`NotificationCounts::admin`); the
/// emulator's thread counts them and the admin reads them. `0` at the start.
std::atomic<unsigned> s_AdminNotifications{0};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one front end's, see above
/// A drive's missing disk's (`NotificationCounts::missing_disk`), as above.
std::atomic<unsigned> s_MissingDiskNotifications{0};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one front end's, see above
/// Previous's own (`NotificationCounts::previous`), as above.
std::atomic<unsigned> s_PreviousNotifications{0};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one front end's, see above
/// The latest speed reading; the emulator's thread publishes it and the
/// admin reads it.
Seqlock<SpeedReading> s_Speed;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one NeXT's, see above

}  // namespace

next::Dialog DialogOf(prvsly_start_disk disk) {
  switch (disk) {
    case PRVSLY_START_DISK_SCSI:
      return next::Dialog::NoStartDiskScsi;
    case PRVSLY_START_DISK_OPTICAL:
      return next::Dialog::NoStartDiskOptical;
    case PRVSLY_START_DISK_FLOPPY:
      return next::Dialog::NoStartDiskFloppy;
  }
  return next::Dialog::Stopped;
}

void NoteStartDiskCheck() { SetDialog(next::Dialog::Starting); }

void SetDialog(next::Dialog dialog) {
  s_RunNow.dialog = dialog;
  s_RunNow.screen = next::Screen::Other;
  s_PublishedRun.Publish(s_RunNow);
}

void NoteRunProgress(const RunProgress &progress) {
  s_RunNow.progress = progress;
  s_RunNow.screen = next::Screen::Other;
  s_PublishedRun.Publish(s_RunNow);
}

void NoteScreen(next::Screen screen) {
  if (s_RunNow.screen == screen) {
    return;
  }
  s_RunNow.screen = screen;
  s_PublishedRun.Publish(s_RunNow);
}

NextRun LatestRun() { return s_PublishedRun.Read().value_or(NextRun{}); }

void PublishSettings(const SettingsReading &reading) { s_Settings.Publish(reading); }

SettingsReading LatestSettings() { return s_Settings.Read().value_or(SettingsReading{}); }

void SetMenuShown(bool shown) { s_MenuShown.store(shown, std::memory_order_relaxed); }

bool MenuShown() { return s_MenuShown.load(std::memory_order_relaxed); }

void NoteNotificationPosted(prvsly_notice notice) {
  switch (notice) {
    case PRVSLY_NOTICE_ADMIN:
      s_AdminNotifications.fetch_add(1U, std::memory_order_relaxed);
      return;
    case PRVSLY_NOTICE_MISSING_DISK:
      s_MissingDiskNotifications.fetch_add(1U, std::memory_order_relaxed);
      return;
    case PRVSLY_NOTICE_PREVIOUS:
      s_PreviousNotifications.fetch_add(1U, std::memory_order_relaxed);
      return;
  }
}

NotificationCounts NotificationsPosted() {
  return {.admin = s_AdminNotifications.load(std::memory_order_relaxed),
          .missing_disk = s_MissingDiskNotifications.load(std::memory_order_relaxed),
          .previous = s_PreviousNotifications.load(std::memory_order_relaxed)};
}

void PublishSpeed(const SpeedReading &reading) { s_Speed.Publish(reading); }

std::optional<SpeedReading> LatestSpeed() { return s_Speed.Read(); }

}  // namespace prvsly::machine
