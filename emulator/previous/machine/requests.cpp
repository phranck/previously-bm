/**
 * @file requests.cpp
 * @brief The requests to restart the NeXT, to start it from a disk image,
 *        to start it with the settings `previous.cfg` holds,
 *        to switch it off at once, to press its power key, to set or eject
 *        its drives, to switch its NeXTdimension on or off, and to change
 *        their connections, to start it again with the Cockpit's settings
 *        once it has switched itself off, to put a file in an image's place
 *        while no drive holds the image, and to restart or switch off the Pi.
 *
 * The Pi's power button asks on core 0, and the Cockpit and the admin on
 * core 1, where the emulator takes each request up at its next tick. Every
 * request is atomic, so none relies on the admin taking turns with the
 * emulator (SEI CERT CON02-C): the Pi's power is one value, a request without
 * a payload a flag the asker raises with release and the emulator takes with
 * an acquire-release exchange, and a request with a payload a `Mailbox`
 * (`core/concurrency/mailbox.hpp`), whose letter is written before the box is
 * marked full.
 *
 * While the NeXT runs, the Pi doesn't switch off or restart at once: the
 * NeXT's power key is pressed, the NeXT asks itself and shuts down, and the
 * Pi follows once it has switched itself off (`core/next/next_shutdown.hpp`),
 * so NeXTSTEP's disks are left clean. Meanwhile any core may ask whether a
 * restart or a switching off of the Pi is under way
 * (`prvsly_next_power_under_way()`), which the admin's status announces.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/concurrency/mailbox.hpp"
#include "core/next/next_choices.hpp"
#include "core/next/next_shutdown.hpp"
#include "core/storage/emmc_runtime.hpp"
#include "core/text/copy_text.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/input/next_input.h"
#include "emulator/previous/machine/blank_disks.hpp"
#include "emulator/previous/machine/machine_internal.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/next_settings.hpp"
#include "emulator/previous/machine/state.hpp"
#include "host/admin.h"
#include "host/clock.h"
#include "host/log.h"
#include "host/system.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <span>
#include <string_view>

#include <configuration.h>

namespace {

/// No restart or switching off asked for: `PRVSLY_POWER_NONE`, the start,
/// and what each take-up leaves; otherwise `PRVSLY_POWER_RESTART`,
/// `PRVSLY_POWER_OFF`, `kRestartAtOnce` or `kOffAtPi`.
constexpr int kNoPower = PRVSLY_POWER_NONE;
/// The Pi's restart at once, without asking the NeXT
/// (`prvsly_next_request_restart_at_once()`): `2`, beside
/// `PRVSLY_POWER_RESTART` and `PRVSLY_POWER_OFF`. It stays out of
/// `next_machine.h`, whose `prvsly_next_request_power()` takes every value
/// but `0` as switching off.
constexpr int kRestartAtOnce = 2;
static_assert(kRestartAtOnce != kNoPower && kRestartAtOnce != PRVSLY_POWER_RESTART && kRestartAtOnce != PRVSLY_POWER_OFF, "the restart at once is a request of its own");
/// Switching the Pi off from its power key or power button
/// (`prvsly_next_press_power()`), whose Power panel the person answers: `3`.
constexpr int kOffAtPi = 3;
static_assert(kOffAtPi != kNoPower && kOffAtPi != PRVSLY_POWER_RESTART && kOffAtPi != PRVSLY_POWER_OFF && kOffAtPi != kRestartAtOnce,
              "switching off at the Pi is a request of its own");
/// What the log says when the Pi restarts at once, before `Power()`'s own
/// line; `tests/desktop/run.py` reads it.
constexpr const char *kRestartAtOnceLine = "the Pi restarts at once, without the NeXT switching itself off";
/// What the log says when the card refuses to reset the admin's start count
/// before the Pi goes down, so the admin may stay off at the next start.
constexpr const char *kStartsKeptLine = "the admin's start count could not be reset, so the admin may stay off at the next start";
/// What the log hears where the card refuses the admin's sessions before a restart.
constexpr const char *kSessionsLostLine = "the admin's sessions could not be kept, so the restart signs every browser out";
/// A disk image's path in a request, with its NUL: as many bytes as a SCSI
/// disk's `szImageName`, Previous's `FILENAME_MAX` (`1024` on the Pi's newlib
/// and on the desktop). A drive takes up to `next::kCardPathBytes` less one
/// of them (`PutImage()`), which holds every path on the card (`640` bytes,
/// `card::kPathBytes`).
constexpr std::size_t kPathBytes = sizeof(SCSIDISK::szImageName);
/// A disk image's path, up to `kPathBytes` less one characters and its NUL.
using ImagePath = std::array<char, kPathBytes>;

/// The Pi's restart or switching off asked for, from any core: `kNoPower`,
/// `PRVSLY_POWER_RESTART`, `PRVSLY_POWER_OFF`, `kRestartAtOnce` or
/// `kOffAtPi`; `kNoPower` at the start.
std::atomic<int> s_Power{kNoPower};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one request, see above

/// The Pi's restart or switching off under way, which any core reads
/// (`prvsly_next_power_under_way()`): `PRVSLY_POWER_RESTART`,
/// `PRVSLY_POWER_OFF`, or `PRVSLY_POWER_NONE`, the start. The askers set it
/// with their request, and the emulator's thread as it takes one back.
std::atomic<int> s_UnderWay{PRVSLY_POWER_NONE};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one announcement, see above

/// The Pi's request waiting for the NeXT to switch itself off; only the
/// emulator's thread touches it.
prvsly::next::NextShutdown s_Shutdown;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one wait, see above

/// What the log says when a request to switch the Pi off lapses, and the
/// request is dropped (`NextShutdown::LapsedAt()`). Its start is what
/// `tests/pi/dialogwatch.py` waits for (`POWER_LAPSED`).
constexpr const char *kLapsedOffLine = "the NeXT did not switch itself off in time; the Pi stays on";
/// What the log says when a request to restart the Pi lapses: the request
/// still waits, and the Pi restarts once the NeXT has switched itself off
/// (`NextShutdown::LapsedAt()`). Its start is `kLapsedOffLine`'s.
constexpr const char *kLapsedRestartLine =
    "the NeXT did not switch itself off in time; the Pi still restarts once the NeXT is off";
/// What the log says when a request to start the NeXT again with the Cockpit's
/// settings lapses: the request still waits, and the NeXT starts with
/// them once it has switched itself off (`NextShutdown::LapsedAt()`). Its
/// start is `kLapsedOffLine`'s.
constexpr const char *kLapsedStartLine =
    "the NeXT did not switch itself off in time; it still starts with its new settings once it is off";
/// What the log says as the NeXT is asked to switch itself off for the Cockpit's
/// settings (`prvsly::machine::RequestSettingsStart()`);
/// `tests/desktop/run.py` reads it.
constexpr const char *kSettingsAskedLine =
    "the NeXT is asked to switch itself off, and then it starts again with its new settings";

/// What the log says when the requests answer NeXTSTEP's Power panel, which
/// their power key raised, with Return, its default button Turn It Off.
constexpr const char *kPanelAnsweredLine = "NeXTSTEP's Power panel is answered with Turn It Off";

/// What the log says as a NeXTdimension change switches the board on.
constexpr const char *kDimensionOnLine = "the NeXTdimension is switched on, as asked";
/// What the log says as one switches it off.
constexpr const char *kDimensionOffLine = "the NeXTdimension is switched off, as asked";
/// What the log says as the NeXT is to start with the settings the admin
/// wrote into `previous.cfg` (`StartWithFileSettings()`).
constexpr const char *kFileSettingsLine = "the NeXT is to start with previous.cfg as it stands";

/// The SCSI drives a drive request may set: `ESP_MAX_DEVS`, `7`, numbered from `0`.
constexpr unsigned kScsiDrives = ESP_MAX_DEVS;

// A drive request's kinds are Previous's own, and the Disks panel's.
static_assert(PRVSLY_DRIVE_NONE == SD_NONE && PRVSLY_DRIVE_HARD_DISK == SD_HARDDISK && PRVSLY_DRIVE_CD_ROM == SD_CD,
              "PRVSLY_DRIVE_* follow Previous's SCSI_DEVTYPE");
static_assert(static_cast<int>(prvsly::next::ScsiDevice::None) == SD_NONE && static_cast<int>(prvsly::next::ScsiDevice::HardDisk) == SD_HARDDISK &&
                  static_cast<int>(prvsly::next::ScsiDevice::CdRom) == SD_CD,
              "next::ScsiDevice follows Previous's SCSI_DEVTYPE");

/** @brief One SCSI drive to be set (`prvsly_next_request_drive()`). */
struct DriveRequest {
  /// The drive, from `0` to `kScsiDrives` less one; `0` at the start.
  unsigned slot = 0;
  /// What it is to be, Previous's `SCSI_DEVTYPE`; none at the start.
  SCSI_DEVTYPE device = SD_NONE;
  /// Its image, up to `kPathBytes` less one characters; empty, no disk, at
  /// the start.
  ImagePath path{};
  /// `PRVSLY_DRIVE_KEEP_PROTECTION`, `0` or `1`; the protection kept at the
  /// start.
  int write_protected = PRVSLY_DRIVE_KEEP_PROTECTION;
};

/** @brief One optical or floppy connection change. */
struct ConnectionRequest {
  /// The drive, from `7` to `9`; `7` at the start.
  unsigned slot = prvsly::next::kFirstOpticalDrive;
  /// Whether the drive is connected; `0` for disconnected.
  int connected = 0;
};

/** @brief One drive eject. */
struct EjectRequest {
  /// The drive, from `0` to `9`; `0` at the start.
  unsigned slot = 0;
};

/** @brief One blank floppy to create and insert. */
struct BlankFloppyRequest {
  /// The image size in bytes, one of `next::kFloppyBlanks`; `0` at the start.
  unsigned bytes = 0;
  /// Whether the inserted image is write protected; `0` for writable.
  int write_protected = 0;
};

/** @brief One file to put in another's place while no drive holds an image
 *         (`prvsly_next_request_place()`). */
struct PlaceRequest {
  ImagePath from{};     ///< The file, in the settings' form; empty at the start.
  ImagePath to{};       ///< The path it takes, in the same form; empty at the start.
  ImagePath guarded{};  ///< The image no drive may hold, in the same form; empty at the start.
};

/**
 * @brief The requests besides the Pi's power, from the Cockpit, the admin
 *        and the desktop's script.
 *
 * A request without a payload is a flag the asker raises (`Raise()`) and the
 * emulator takes down (`TakeRaised()`), so a second ask before the take is
 * the same request. A request with a payload is a `Mailbox`, which refuses a
 * second one until the emulator has taken the first.
 */
struct Requests {
  /// The NeXT to start again; lowered at the start and once taken up. The
  /// emulator raises it too, for the Cockpit's Restart NeXT.
  std::atomic<bool> restart{false};
  /// The NeXT to start with the settings `previous.cfg` holds now
  /// (`StartWithFileSettings()`); lowered at the start and once taken up.
  std::atomic<bool> file_settings{false};
  /// The disk image the NeXT is to start from (`StartFrom()`); none waits at
  /// the start, and another is dropped while one waits.
  prvsly::Mailbox<ImagePath> start_from{};
  /// The NeXT to be switched off at once (`SwitchOffNow()`); lowered at the
  /// start and once taken up, also where the NeXT did not run by then. It
  /// waits only while the NeXT runs, so it never ends a wait to switch the
  /// NeXT on again (`prvsly_next_pending_requests()`).
  std::atomic<bool> switch_off{false};
  /// The NeXT to be asked to switch itself off and then started again with
  /// the settings held for its next start
  /// (`prvsly::machine::RequestSettingsStart()`); lowered at the start and
  /// once taken up. It waits only while the NeXT runs, as `switch_off`.
  std::atomic<bool> settings_start{false};
  /// The NeXT's power key to be pressed, for the admin's kiosk
  /// (`prvsly_next_request_power_key()`); lowered at the start and once taken
  /// up. It waits only while the NeXT runs, as `switch_off`.
  std::atomic<bool> power_key{false};
  /// The admin asks to answer a Power panel; checked at the next tick, never
  /// sent as an unchecked Return to the NeXT. Lowered at the start.
  std::atomic<bool> panel_answer{false};
  /// The SCSI drive to be set; none waits at the start, and another is
  /// refused while one waits.
  prvsly::Mailbox<DriveRequest> drive{};
  /// The optical or floppy connection to be set; none waits at the start,
  /// and another is refused while one waits.
  prvsly::Mailbox<ConnectionRequest> connection{};
  /// The drive to be ejected; none waits at the start, and another is
  /// refused while one waits.
  prvsly::Mailbox<EjectRequest> eject{};
  /// The blank floppy to create and insert; none waits at the start, and
  /// another is refused while one waits.
  prvsly::Mailbox<BlankFloppyRequest> blank_floppy{};
  /// The NeXTdimension change to make (`prvsly::machine::RequestDimension()`);
  /// none waits at the start, and another is refused while one waits.
  prvsly::Mailbox<prvsly::machine::DimensionChange> dimension{};
  /// The file to put in place (`HandlePlacement()`); none waits at the start,
  /// and another is refused while one waits or its outcome is not taken
  /// (`place_outcome`).
  prvsly::Mailbox<PlaceRequest> place{};
  /// The outcome of the placement asked last: `PRVSLY_PLACE_NONE` at the
  /// start and once taken, `PRVSLY_PLACE_WAITS` from the ask until the
  /// emulator answers, then `PRVSLY_PLACE_DONE`, `PRVSLY_PLACE_HELD` or
  /// `PRVSLY_PLACE_FAILED`. The asker sets it to waiting before it posts, so
  /// the emulator's answer always comes after it.
  std::atomic<int> place_outcome{PRVSLY_PLACE_NONE};
};

/// The requests besides the Pi's power.
Requests s_Requests;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one set, see above

/// What the log says before the image a placement finds in a drive.
constexpr const char *kPlaceHeldLine = "a file is not put in place, because a drive holds ";
/// What the log says before the file in the image's place that a placement cannot remove. On the Pi the card refuses
/// while the file is open anywhere in the kernel (`FF_FS_LOCK` in `scripts/build/circle_options.mk`), and circle-newlib
/// then sets `errno` to `EACCES`.
constexpr const char *kPlaceNotRemovedLine = "a file in an image's place is not removed: ";
/// What the log says before the file a placement cannot rename into the image's place, for the same reasons; the
/// placement then answers `PRVSLY_PLACE_FAILED`.
constexpr const char *kPlaceNotRenamedLine = "a file is not put in place, because it cannot be renamed: ";

/**
 * @brief Logs a step of a placement the card refused: the line, the path and the C library's error number.
 * @param line What the log says first, `kPlaceNotRemovedLine` or `kPlaceNotRenamedLine`.
 * @param path The file the step was refused for, in the settings' form.
 * @param error `errno` as the step left it; `0` where the C library set none.
 */
void LogPlaceStep(const char *line, const char *path, int error) {
  prvsly::TextLine text;
  text << line << path << ", errno " << error;
  prvsly_log(text.CString());
}

/**
 * @brief Whether one of a set of drives holds an image.
 * @tparam Disk Previous's drive: `SCSIDISK`, `MODISK` or `FLPDISK`.
 * @param drives The drives.
 * @param image The image, in the settings' form.
 * @return `true` where a disk is in one of them and its image is @p image.
 */
template <typename Disk>
bool AnyHolds(std::span<const Disk> drives, std::string_view image) {
  return std::ranges::any_of(drives, [image](const Disk &disk) { return disk.bDiskInserted && std::string_view{static_cast<const char *>(disk.szImageName)} == image; });
}

/**
 * @brief Whether a set of Previous's settings has an image in any drive:
 *        a SCSI target, an optical drive or one of the floppy drives.
 * @param params The settings.
 * @param image The image, in the settings' form.
 * @return `true` where one of them holds it.
 */
bool HoldsImage(const CNF_PARAMS &params, std::string_view image) {
  return AnyHolds(std::span<const SCSIDISK>{params.SCSI.target}, image) || AnyHolds(std::span<const MODISK>{params.MO.drive}, image) ||
         AnyHolds(std::span<const FLPDISK>{params.Floppy.drive}, image);
}

/**
 * @brief Puts a file in place unless a drive holds the guarded image, which
 *        it checks in the drives the NeXT runs with and in those it starts
 *        with next (`prvsly::machine::NextStartSettings()`), since a drive
 *        change can wait for the next start while the running NeXT still
 *        holds the old image. A removal or rename the card refuses is logged
 *        (`LogPlaceStep()`).
 * @param request The file, its new path and the guarded image.
 * @return `PRVSLY_PLACE_HELD`, `PRVSLY_PLACE_DONE` or `PRVSLY_PLACE_FAILED`.
 */
int Place(const PlaceRequest &request) {
  const std::string_view guarded{request.guarded.data()};
  if (HoldsImage(ConfigureParams, guarded) || HoldsImage(prvsly::machine::NextStartSettings(), guarded)) {
    prvsly::TextLine line;
    line << kPlaceHeldLine << guarded;
    prvsly_log(line.CString());
    return PRVSLY_PLACE_HELD;
  }
  errno = 0;
  if (std::remove(request.to.data()) != 0 && errno != ENOENT) {  // the card renames only onto a free name; a missing file is fine
    LogPlaceStep(kPlaceNotRemovedLine, request.to.data(), errno);
  }
  errno = 0;
  if (std::rename(request.from.data(), request.to.data()) != 0) {
    LogPlaceStep(kPlaceNotRenamedLine, request.from.data(), errno);
    return PRVSLY_PLACE_FAILED;
  }
  return PRVSLY_PLACE_DONE;
}

/**
 * @brief Raises a request's flag: any core.
 * @param flag The request, which the emulator takes up at its next tick.
 */
void Raise(std::atomic<bool> &flag) { flag.store(true, std::memory_order_release); }

/**
 * @brief Takes a request's flag down: the emulator only.
 * @param flag The request.
 * @return `true` where it was raised, which it is no longer; `false` where it
 *         was not.
 */
bool TakeRaised(std::atomic<bool> &flag) { return flag.exchange(false, std::memory_order_acq_rel); }

/**
 * @brief Whether a request's flag is raised: any core.
 * @param flag The request.
 * @return `true` while it waits for the emulator; `false` otherwise.
 */
bool Raised(const std::atomic<bool> &flag) { return flag.load(std::memory_order_acquire); }

/**
 * @brief Puts a disk image into a drive of the NeXT's settings as the Cockpit's
 *        Disks panel holds them.
 *
 * The log hears @p subject, `" does not fit a drive: "` and the path for one
 * longer than the settings' paths take (`next::kCardPathBytes` less one).
 *
 * @param drive The drive.
 * @param path The image; empty for none, which leaves the drive without a disk.
 * @param subject What the log names for a path that does not fit.
 * @return `false` for a path that does not fit, and the drive is then as it
 *         was; `true` otherwise.
 */
bool PutImage(prvsly::machine::DriveSettings &drive, std::string_view path, std::string_view subject) {
  if (path.empty()) {
    drive.inserted = false;
    drive.image.Clear();
    return true;
  }
  if (!drive.image.Set(path)) {
    prvsly::TextLine line;
    line << subject << " does not fit a drive: " << path;
    prvsly_log(line.CString());
    return false;
  }
  drive.inserted = true;
  return true;
}

/**
 * @brief Starts the NeXT again from a disk image, as its first SCSI hard disk,
 *        the way the Cockpit does it with its Disks panel, Start From SCSI
 *        Disk and Restart NeXT (`prvsly::machine::CloseWithSettings()`).
 *
 * SCSI target `next::kStartTarget` becomes a hard disk with the image in it
 * and its write protection kept, the NeXT starts from SCSI, and it starts
 * again with them at once in one reset, NeXTSTEP not shut down, since this is
 * the way back into a system that no longer starts. The log hears
 * `"the NeXT starts again from "` and the path.
 *
 * @param path The image, as the request gave it.
 */
void StartFrom(const char *path) {
  prvsly::TextLine line;
  line << "the NeXT starts again from " << path;
  prvsly_log(line.CString());
  const prvsly::machine::NextSettings shown = prvsly::machine::ReadNextSettings();
  prvsly::machine::NextSettings chosen = shown;
  prvsly::machine::DriveSettings &disk = chosen.drives.at(prvsly::next::kStartTarget);
  if (!PutImage(disk, path, "the image to start from")) {
    return;
  }
  disk.device = prvsly::next::ScsiDevice::HardDisk;
  chosen.start_from = prvsly::next::StartDeviceOf(prvsly::next::BootDevice::ScsiDisk);
  prvsly::machine::CloseWithSettings(chosen, shown, prvsly::machine::AfterSettings::RestartNext);
}

/**
 * @brief Sets one SCSI drive the way the Cockpit's Disks panel sets it
 *        (`prvsly::machine::CloseWithSettings()`).
 *
 * A hard disk changed, or a drive of another kind, needs the NeXT started
 * again: a NeXT that runs is asked to switch itself off and starts again with
 * the drive. A CD-ROM changed in a drive that is a CD-ROM already goes into
 * the running NeXT at once. The log hears `"the NeXT's SCSI drive "`, the
 * drive and `" is set"`.
 *
 * @param request The drive and what it is to be.
 */
void SetDrive(const DriveRequest &request) {
  prvsly::TextLine line;
  line << "the NeXT's SCSI drive " << request.slot << " is set";
  prvsly_log(line.CString());
  const prvsly::machine::NextSettings shown = prvsly::machine::ReadNextSettings();
  prvsly::machine::NextSettings chosen = shown;
  prvsly::machine::DriveSettings &drive = chosen.drives.at(request.slot);
  if (!PutImage(drive, request.path.data(), "the image for a SCSI drive")) {
    return;
  }
  drive.device = static_cast<prvsly::next::ScsiDevice>(request.device);
  if (request.write_protected != PRVSLY_DRIVE_KEEP_PROTECTION) {
    drive.write_protected = request.write_protected != 0;
  }
  prvsly::machine::CloseWithSettings(chosen, shown, prvsly::machine::AfterSettings::Nothing);
}

/**
 * @brief Connects or disconnects an optical or floppy drive as the Cockpit does.
 *
 * Disconnecting also ejects the current image and clears write protection. A changed connection restarts the NeXT after NeXTSTEP has shut down.
 *
 * @param request The drive and its requested connection.
 */
void SetDriveConnection(const ConnectionRequest &request) {
  prvsly::TextLine line;
  line << "the NeXT's drive connection " << request.slot << " is set for its next start";
  prvsly_log(line.CString());
  const prvsly::machine::NextSettings shown = prvsly::machine::ReadNextSettings();
  prvsly::machine::NextSettings chosen = shown;
  prvsly::machine::DriveSettings &drive = chosen.drives.at(request.slot);
  drive.connected = request.connected != 0;
  if (!drive.connected) {
    drive.inserted = false;
    drive.image.Clear();
    drive.write_protected = false;
  }
  prvsly::machine::CloseWithSettings(chosen, shown, prvsly::machine::AfterSettings::Nothing);
}

/**
 * @brief Ejects an image from any drive, as the Cockpit's Eject does.
 *
 * A hard disk is ejected as the NeXT restarts after NeXTSTEP has shut down. A CD-ROM, an optical disk or a floppy is ejected at once. Image path and write protection are cleared. The connection and a CD-ROM or floppy target's kind are kept.
 *
 * @param request The drive to eject.
 */
void EjectDrive(const EjectRequest &request) {
  prvsly::TextLine line;
  line << "the NeXT's drive " << request.slot << " is ejected";
  prvsly_log(line.CString());
  const prvsly::machine::NextSettings shown = prvsly::machine::ReadNextSettings();
  prvsly::machine::NextSettings chosen = shown;
  prvsly::machine::DriveSettings &drive = chosen.drives.at(request.slot);
  drive.inserted = false;
  drive.image.Clear();
  drive.write_protected = false;
  prvsly::machine::CloseWithSettings(chosen, shown, prvsly::machine::AfterSettings::Nothing);
}

/**
 * @brief Finds a blank floppy by its size.
 *
 * @param bytes The requested image size.
 * @return Its table entry, or null for a size Previous does not take.
 */
const prvsly::next::BlankDisk *BlankFloppyOf(unsigned bytes) {
  for (const prvsly::next::BlankDisk &blank : prvsly::next::kFloppyBlanks) {
    if (blank.bytes == bytes) {
      return &blank;
    }
  }
  return nullptr;
}

/**
 * @brief Creates and inserts a blank floppy as the Cockpit's New Blank Disk... does.
 *
 * The image is written without overwriting an existing name and inserted. The drive is connected if necessary. With an already connected drive, the image goes in at once. With a disconnected one, the connection and insertion take effect as the NeXT restarts after NeXTSTEP has shut down.
 *
 * @param request The image size and requested write protection.
 */
void MakeBlankFloppy(const BlankFloppyRequest &request) {
  const prvsly::next::BlankDisk *blank = BlankFloppyOf(request.bytes);
  if (blank == nullptr) {
    return;
  }
  std::array<char, prvsly::next::kCardPathBytes> path{};
  if (prvsly::machine::MakeBlankDisk(*blank, path) != prvsly::machine::BlankOutcome::Made) {
    prvsly_log("the blank floppy could not be made");
    return;
  }
  prvsly::TextLine line;
  line << "the blank floppy " << path.data() << " is made";
  prvsly_log(line.CString());
  const prvsly::machine::NextSettings shown = prvsly::machine::ReadNextSettings();
  prvsly::machine::NextSettings chosen = shown;
  prvsly::machine::DriveSettings &drive = chosen.drives.at(prvsly::next::kFirstFloppyDrive);
  drive.connected = true;
  drive.inserted = true;
  static_cast<void>(drive.image.Set(path.data()));
  drive.write_protected = request.write_protected != 0;
  prvsly::machine::CloseWithSettings(chosen, shown, prvsly::machine::AfterSettings::Nothing);
}

/**
 * @brief Switches the NeXTdimension on or off, with its memory and ROM, as the
 *        Cockpit's settings do (`prvsly::machine::CloseWithSettings()`).
 *
 * A NeXT that runs is asked to switch itself off and starts again with it, as
 * the Cockpit's Machine panel starts it; while the NeXT doesn't run, the Pi
 * restarts with it. The log hears `kDimensionOnLine` or `kDimensionOffLine`.
 *
 * @param change The board's state, memory and ROM.
 */
void SetDimension(const prvsly::machine::DimensionChange &change) {
  prvsly_log(change.enabled ? kDimensionOnLine : kDimensionOffLine);
  const prvsly::machine::NextSettings shown = prvsly::machine::ReadNextSettings();
  prvsly::machine::NextSettings chosen = shown;
  chosen.dimension = change.enabled;
  if (change.memory) {
    chosen.dimension_memory = change.memory;
  }
  chosen.dimension_rom = change.rom;
  // Previous's missing ROM dialog switches the board off in memory only, while previous.cfg keeps it on, so the
  // settings it opened with name the other state and the change is written even where memory already has it.
  prvsly::machine::NextSettings opened = shown;
  opened.dimension = !change.enabled;
  prvsly::machine::CloseWithSettings(chosen, opened,
                                     prvsly::machine::NextRuns() ? prvsly::machine::AfterSettings::Nothing
                                                                 : prvsly::machine::AfterSettings::RestartPi);
}

/**
 * @brief Starts the NeXT with the settings `previous.cfg` holds now, which
 *        the admin wrote, the way the Cockpit's settings start it.
 *
 * The file's settings are held for the NeXT's next start
 * (`prvsly::machine::HoldFileSettings()`). A NeXT that runs is asked to switch
 * itself off and starts again with them (`prvsly::machine::RequestSettingsStart()`),
 * which this tick takes up further on. While it doesn't run, the Pi restarts,
 * as for the admin's NeXTdimension change, so a Previous that stopped for good
 * starts with the file as well. The log hears `kFileSettingsLine`.
 */
void StartWithFileSettings() {
  prvsly_log(kFileSettingsLine);
  prvsly::machine::HoldFileSettings();
  if (prvsly::machine::NextRuns()) {
    prvsly::machine::RequestSettingsStart();
    return;
  }
  prvsly_next_request_power(PRVSLY_POWER_RESTART);
}

/**
 * @brief Restarts or switches off the Pi, the NeXT's files written out first.
 *
 * Every restart and switching off of the Pi ends here, whether the admin, the
 * Cockpit, the kiosk or the power button asked for it, so it is where a boot
 * ends cleanly: the admin's start count is reset (`prvsly_admin_reset_starts()`),
 * and restarts in a row never count as starts the admin did not survive
 * (`interface/admin-frame/start_guard.hpp`). A card that refuses the reset
 * leaves the count as a crash would, and the Pi goes down either way. A
 * restart then keeps the admin's sessions for the next start
 * (`prvsly_admin_keep_sessions()`), so nobody has to sign in again; a
 * switching off keeps none, and a card that refuses them signs everybody out
 * but restarts the Pi all the same.
 *
 * From its start the Pi's power is under way (`prvsly_next_power_under_way()`),
 * also for the power key's request, which only now is certain, and no longer
 * once the Pi stays on.
 *
 * The log hears `"the Pi switches off"` or `"the Pi restarts"`, and before it
 * `kStartsKeptLine` when the reset is refused, and how many sessions a restart
 * keeps or `kSessionsLostLine` when the card refuses them.
 *
 * @param clean Whether the guest completed shutdown before this request.
 * @param off `true` to switch off (`prvsly_power_off()`), `false` to restart
 *        (`prvsly_reboot()`).
 */
void Power(bool off, bool clean = true) {
  auto &medium = prvsly::emmc::medium;
  const auto confirmed = medium.confirmed;
  medium.confirmed.reset();
  s_UnderWay.store(off ? PRVSLY_POWER_OFF : PRVSLY_POWER_RESTART, std::memory_order_release);
  if (!prvsly::machine::WriteFilesOut()) {
    s_UnderWay.store(PRVSLY_POWER_NONE, std::memory_order_release);
    prvsly_log("the Pi stays on because the NeXT's files could not be synchronized");
    return;
  }
  if (confirmed && clean && !off) {
    unsigned used = 0;
    for (const CNF_PARAMS *params : {&ConfigureParams, &prvsly::machine::NextStartSettings()}) {
      unsigned bit = 1;
      for (const auto &target : params->SCSI.target) {
        if (target.nDeviceType != SD_NONE || target.bDiskInserted) {
          used |= bit;
        }
        bit <<= 1U;
      }
    }
    const bool created = medium.allocate && medium.allocate(*confirmed, used);
    if (medium.finished) medium.finished(created);
    if (!created) {
      prvsly_log("eMMC allocation failed. Check the layout and unused space before retrying.");
      s_UnderWay.store(PRVSLY_POWER_NONE, std::memory_order_release);
      return;
    }
  }
  if (prvsly_admin_reset_starts() == 0) {
    prvsly_log(kStartsKeptLine);
  }
  if (off) {
    prvsly_log("the Pi switches off");
    prvsly_power_off();
    return;
  }
  const int kept = prvsly_admin_keep_sessions();
  if (kept < 0) {
    prvsly_log(kSessionsLostLine);
  } else if (kept > 0) {
    prvsly::TextLine line;
    line << "the admin keeps " << kept << " sessions for the next start";
    prvsly_log(line.CString());
  }
  prvsly_log("the Pi restarts");
  prvsly_reboot();
}

/**
 * @brief Asks the NeXT that runs to switch itself off: its power key is
 *        pressed, and NeXTSTEP asks and shuts down. What follows waits until
 *        it has (`prvsly::machine::FinishShutdown()`), or until the wait
 *        lapses (`NextShutdown::LapsedAt()`).
 * @param after What follows once the NeXT has switched itself off.
 * @param answer Who answers NeXTSTEP's Power panel (`AnswerPowerPanel()`).
 * @param line What the log hears first.
 */
void AskNextToSwitchOff(prvsly::next::PiPower after, prvsly::next::PanelAnswer answer, const char *line) {
  prvsly_log(line);
  s_Shutdown.Ask(after, prvsly_time(), answer);
  prvsly_next_press_power_key();
}

/**
 * @brief What the log says when a request's wait for the NeXT lapses.
 * @param lapsed The request.
 * @return `kLapsedRestartLine` for the Pi's restart, `kLapsedStartLine` for
 *         the NeXT's start with the Cockpit's settings, `kLapsedOffLine`
 *         for switching the Pi off.
 */
const char *LapsedLine(prvsly::next::PiPower lapsed) {
  switch (lapsed) {
    case prvsly::next::PiPower::Restart:
      return kLapsedRestartLine;
    case prvsly::next::PiPower::StaysOn:
      return kLapsedStartLine;
    case prvsly::next::PiPower::Off:
      break;
  }
  return kLapsedOffLine;
}

/**
 * @brief Answers NeXTSTEP's Power panel with Return while the NeXT is asked
 *        to switch itself off, so nobody has to be at the Pi for it.
 *
 * Only the panel of a request whose person already chose is answered: the
 * Cockpit's settings, Restart Previously and Power Off, and the admin's
 * (`next::PanelAnswer::Requests`), looked for every
 * `NextShutdown::kPanelLookSeconds` while it waits
 * (`prvsly::machine::PowerPanelShown()`). The power key and the Pi's power
 * button leave it to the person at the Pi (`prvsly_next_press_power()`). An
 * application's question about unsaved documents is not the panel, and
 * stays for the person.
 *
 * @param now The time, in seconds.
 */
void AnswerPowerPanel(double now) {
  const bool kiosk = TakeRaised(s_Requests.panel_answer);
  if (!prvsly::machine::NextRuns() || (!kiosk && !s_Shutdown.PanelLookDue(now)) || !prvsly::machine::PowerPanelShown()) {
    return;
  }
  prvsly_log(kPanelAnsweredLine);
  prvsly_next_tap_key(PRVSLY_USAGE_RETURN);
  s_Shutdown.PanelAnswered(now);
}

}  // namespace

namespace prvsly::machine {

bool PowerRequested() {
  return s_Power.load(std::memory_order_acquire) != kNoPower;
}

void HandleRequests() {
  if (const std::optional<ImagePath> path = s_Requests.start_from.Take()) {
    StartFrom(path->data());
  }
  if (const std::optional<DriveRequest> drive = s_Requests.drive.Take()) {
    SetDrive(*drive);
  }
  if (const std::optional<ConnectionRequest> connection = s_Requests.connection.Take()) {
    SetDriveConnection(*connection);
  }
  if (const std::optional<EjectRequest> eject = s_Requests.eject.Take()) {
    EjectDrive(*eject);
  }
  if (const std::optional<BlankFloppyRequest> blank_floppy = s_Requests.blank_floppy.Take()) {
    MakeBlankFloppy(*blank_floppy);
  }
  if (const std::optional<DimensionChange> dimension = s_Requests.dimension.Take()) {
    SetDimension(*dimension);
  }
  if (TakeRaised(s_Requests.file_settings)) {
    StartWithFileSettings();
  }
  HandlePlacement();
  if (TakeRaised(s_Requests.restart)) {
    prvsly_log("the NeXT starts again, as asked");
    // A NeXT that waits to be started is started here as well, and the run then leaves its own start after the wait
    // out (`RunPrevious()` in `previous_run.cpp`). Settings the Cockpit held for this start come with its one reset.
    StartNext();
  }
  // Each flag is taken down first, so one asked while the NeXT was off does not wait for its next run.
  if (TakeRaised(s_Requests.switch_off) && NextRuns()) {
    SwitchOffNow();
  }
  if (TakeRaised(s_Requests.settings_start) && NextRuns()) {
    AskNextToSwitchOff(prvsly::next::PiPower::StaysOn, prvsly::next::PanelAnswer::Requests, kSettingsAskedLine);
  }
  if (TakeRaised(s_Requests.power_key) && NextRuns()) {
    prvsly_next_press_power_key();
  }
  if (const std::optional<prvsly::next::PiPower> lapsed = s_Shutdown.LapsedAt(prvsly_time())) {
    prvsly::emmc::medium.confirmed.reset();
    prvsly_log(LapsedLine(*lapsed));
    if (*lapsed == prvsly::next::PiPower::Off) {
      // A request asked since then is under way in its own right, so only the switching off that lapsed is taken back.
      int off = PRVSLY_POWER_OFF;
      static_cast<void>(s_UnderWay.compare_exchange_strong(off, PRVSLY_POWER_NONE, std::memory_order_acq_rel));
    }
  }
  AnswerPowerPanel(prvsly_time());
  const int power = s_Power.exchange(kNoPower, std::memory_order_acq_rel);
  if (power == kNoPower) {
    return;
  }
  if (power == kRestartAtOnce) {
    prvsly_log(kRestartAtOnceLine);
    Power(false, false);
    return;
  }
  const bool off = power != PRVSLY_POWER_RESTART;
  if (!NextRuns()) {
    Power(off);
    return;
  }
  AskNextToSwitchOff(off ? prvsly::next::PiPower::Off : prvsly::next::PiPower::Restart,
                     power == kOffAtPi ? prvsly::next::PanelAnswer::Person : prvsly::next::PanelAnswer::Requests,
                     off ? "the NeXT is asked to switch itself off, and then the Pi switches off"
                         : "the NeXT is asked to switch itself off, and then the Pi restarts");
}

bool FinishShutdown() {
  const std::optional<prvsly::next::PiPower> power = s_Shutdown.SwitchedOff();
  if (!power) {
    return false;
  }
  if (*power == prvsly::next::PiPower::StaysOn) {
    return true;
  }
  Power(*power == prvsly::next::PiPower::Off);
  return false;
}

void RequestSettingsStart() { Raise(s_Requests.settings_start); }

bool RequestDimension(const DimensionChange &change) { return s_Requests.dimension.Post(change); }

bool DimensionRequested() { return s_Requests.dimension.Holds(); }

bool FileSettingsRequested() { return Raised(s_Requests.file_settings); }

void HandlePlacement() {
  if (const std::optional<PlaceRequest> place = s_Requests.place.Take()) {
    s_Requests.place_outcome.store(Place(*place), std::memory_order_release);
  }
}

}  // namespace prvsly::machine

extern "C" {

void prvsly_next_request_power(int power_off) {
  const int power = power_off != 0 ? PRVSLY_POWER_OFF : PRVSLY_POWER_RESTART;
  s_UnderWay.store(power, std::memory_order_release);
  s_Power.store(power, std::memory_order_release);
}

void prvsly_next_press_power() {
  s_Power.store(kOffAtPi, std::memory_order_release);
}

int prvsly_next_power_under_way() { return s_UnderWay.load(std::memory_order_acquire); }

void prvsly_next_request_panel_answer() { Raise(s_Requests.panel_answer); }

void prvsly_next_request_restart_at_once() {
  s_UnderWay.store(PRVSLY_POWER_RESTART, std::memory_order_release);
  s_Power.store(kRestartAtOnce, std::memory_order_release);
}

void prvsly_next_request_restart() { Raise(s_Requests.restart); }

void prvsly_next_request_file_settings() { Raise(s_Requests.file_settings); }

void prvsly_next_request_switch_off() { Raise(s_Requests.switch_off); }

void prvsly_next_request_power_key() { Raise(s_Requests.power_key); }

void prvsly_next_request_start_from(const char *path) {
  if (path == nullptr) {
    return;
  }
  ImagePath image{};
  prvsly::CopyText(path, image);
  static_cast<void>(s_Requests.start_from.Post(image));  // one at a time: dropped while another waits
}

int prvsly_next_request_drive(unsigned slot, int device, const char *path, int write_protected) {  // NOLINT(bugprone-easily-swappable-parameters): the C API's drive, then its kind
  const bool known = device == PRVSLY_DRIVE_NONE || device == PRVSLY_DRIVE_HARD_DISK || device == PRVSLY_DRIVE_CD_ROM;
  if (slot >= kScsiDrives || !known) {
    return 0;
  }
  DriveRequest request{.slot = slot, .device = static_cast<SCSI_DEVTYPE>(device), .write_protected = write_protected};
  prvsly::CopyText(path == nullptr ? "" : path, request.path);
  return s_Requests.drive.Post(request) ? 1 : 0;
}

int prvsly_next_request_drive_connection(unsigned slot, int connected) {
  if (slot < prvsly::next::kFirstOpticalDrive || slot >= prvsly::next::kDrives || (connected != 0 && connected != 1)) {
    return 0;
  }
  return s_Requests.connection.Post({.slot = slot, .connected = connected}) ? 1 : 0;
}

int prvsly_next_request_eject(unsigned slot) {
  if (slot >= prvsly::next::kDrives) {
    return 0;
  }
  return s_Requests.eject.Post({.slot = slot}) ? 1 : 0;
}

int prvsly_next_request_blank_floppy(unsigned bytes, int write_protected) {
  if (BlankFloppyOf(bytes) == nullptr || (write_protected != 0 && write_protected != 1)) {
    return 0;
  }
  return s_Requests.blank_floppy.Post({.bytes = bytes, .write_protected = write_protected}) ? 1 : 0;
}

int prvsly_next_request_place(const char *from, const char *to, const char *guarded) {
  if (from == nullptr || to == nullptr || guarded == nullptr) {
    return 0;
  }
  int none = PRVSLY_PLACE_NONE;
  if (!s_Requests.place_outcome.compare_exchange_strong(none, PRVSLY_PLACE_WAITS, std::memory_order_acq_rel)) {
    return 0;
  }
  PlaceRequest request{};
  prvsly::CopyText(from, request.from);
  prvsly::CopyText(to, request.to);
  prvsly::CopyText(guarded, request.guarded);
  // The outcome was none, so the emulator has taken the last request and the box is free.
  static_cast<void>(s_Requests.place.Post(request));
  return 1;
}

int prvsly_next_take_place_outcome() {
  // The emulator writes a final outcome once per request and nothing until the next is asked, which only the one
  // asker does after this, so a plain store takes it.
  const int outcome = s_Requests.place_outcome.load(std::memory_order_acquire);
  if (outcome != PRVSLY_PLACE_NONE && outcome != PRVSLY_PLACE_WAITS) {
    s_Requests.place_outcome.store(PRVSLY_PLACE_NONE, std::memory_order_release);
  }
  return outcome;
}

int prvsly_next_pending_requests() {
  // Any core asks, so whether the NeXT runs comes from the run the emulator published.
  const bool runs = prvsly::machine::LatestRun().progress.running;
  const bool waits = prvsly::machine::PowerRequested() || Raised(s_Requests.restart) || Raised(s_Requests.file_settings) || s_Requests.start_from.Holds() || s_Requests.drive.Holds() ||
                     s_Requests.connection.Holds() || s_Requests.eject.Holds() || s_Requests.blank_floppy.Holds() ||
                     s_Requests.dimension.Holds();
  const bool waits_for_a_run = Raised(s_Requests.switch_off) || Raised(s_Requests.settings_start) || Raised(s_Requests.power_key);
  return waits || (waits_for_a_run && runs) ? 1 : 0;
}

}  // extern "C"
