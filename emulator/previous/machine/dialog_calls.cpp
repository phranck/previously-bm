/**
 * @file dialog_calls.cpp
 * @brief Previous's dialogs, answered without one.
 *
 * Previous's SDL front end has settings dialogs of its own
 * (`src/gui-sdl/dlg*.c`); here the Control Board has what they do. What Previous asks
 * its dialogs while it runs is answered here:
 *
 *   a question             no; the question goes to the log
 *   a notice               a notification over the picture
 *   a missing ROM          Previous stops, as the card was searched for one
 *                          before it started (`machine_settings.cpp`)
 *   a missing disk image   that drive is left empty
 *   a missing folder       the one Previous names instead
 *
 * Previous's check of its files asks about the missing ones as the emulator
 * starts and after a change of its settings (`Dialog_CheckFiles` in
 * `dialog.c`, called by `previous_run.cpp` and `change.c`). Only the calls
 * something that is built makes are here.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_choices.hpp"
#include "core/text/copy_text.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/front_calls.h"
#include "emulator/previous/machine/machine_internal.hpp"
#include "emulator/previous/machine/machine_rules.hpp"
#include "host/log.h"

#include <cstddef>
#include <cstdio>
#include <span>
#include <string_view>

// Previous's headers here declare C functions without saying so.
extern "C" {
#include <dialog.h>
}

namespace {

/// The kind Previous names a SCSI target's drive by as it asks for a missing
/// disk: `"SCSI disk"` (`Dialog_CheckFiles` in `dialog.c`).
constexpr std::string_view kScsiDiskType = "SCSI disk";
/// An optical drive's: `"MO disk"`.
constexpr std::string_view kOpticalDiskType = "MO disk";
/// A floppy drive's: `"Floppy"`.
constexpr std::string_view kFloppyDiskType = "Floppy";

/**
 * @brief A drive's row in the Disks panel's list, as Previous names it.
 * @param type Its kind: `kScsiDiskType`, `kOpticalDiskType` or
 *        `kFloppyDiskType`.
 * @param number Its number among the drives of its kind, from `0`.
 * @return The row: the SCSI targets first, then the optical drives
 *         (`next::kFirstOpticalDrive`), then the floppy drive
 *         (`next::kFirstFloppyDrive`); `PRVSLY_NOTICE_NO_DRIVE` for another
 *         kind and for a number past the drives the list has of it.
 */
int DriveRow(std::string_view type, int number) {
  std::size_t first = 0;
  std::size_t drives = 0;
  if (type == kScsiDiskType) {
    drives = prvsly::next::kScsiTargets;
  } else if (type == kOpticalDiskType) {
    first = prvsly::next::kFirstOpticalDrive;
    drives = prvsly::next::kOpticalDrives;
  } else if (type == kFloppyDiskType) {
    first = prvsly::next::kFirstFloppyDrive;
    drives = prvsly::next::kFloppyDrives;
  }
  if (number < 0 || static_cast<std::size_t>(number) >= drives) {
    return PRVSLY_NOTICE_NO_DRIVE;
  }
  return static_cast<int>(first + static_cast<std::size_t>(number));
}

}  // namespace

extern "C" {

/**
 * @brief Previous's settings dialog, which is the Control Board here: nothing changes.
 *
 * Only Previous's `Dialog_DoProperty` (`dialog.c`) calls it, which only
 * Previous's own main loop and shortcuts call, and neither runs here.
 *
 * @param bReset Where `false` goes: the NeXT isn't reset.
 * @param bLoadedSnapshot Where `false` goes: no snapshot was loaded.
 * @return `0`: the dialog was not confirmed, so its caller asks nothing
 *         about a reset.
 */
int Dialog_MainDlg(bool *bReset, bool *bLoadedSnapshot) {  // NOLINT(bugprone-easily-swappable-parameters): Previous's signature (dialog.h)
  *bReset = false;
  *bLoadedSnapshot = false;
  return 0;
}

/**
 * @brief A question of Previous's, answered no.
 *
 * Previous asks, for one, before it writes over a file that is there
 * (`file.c`), which then stays as it is. The log hears
 * `"Previous asks: "`, the question and `" (no)"`.
 *
 * @param text The question, for the log.
 * @return `false`, no.
 */
bool DlgAlert_Query(const char *text) {
  prvsly::TextLine line;
  line << "Previous asks: " << text << " (no)";
  prvsly_log(line.CString());
  return false;
}

/**
 * @brief A notice of Previous's, over the picture.
 *
 * Previous's log sends its alerts here (`Log_AlertDlg` in `debug/log.c`).
 * The log hears `"Previous: "` and the notice, and the picture shows it for
 * 3 s (`prvsly_front_notify`).
 *
 * @param text The notice.
 * @return `true`, as the dialog's OK.
 */
bool DlgAlert_Notice(const char *text) {
  prvsly::TextLine line;
  line << "Previous: " << text;
  prvsly_log(line.CString());
  const prvsly_notification notification{
      .notice = PRVSLY_NOTICE_PREVIOUS, .drive = PRVSLY_NOTICE_NO_DRIVE, .subject = text, .code = ""};
  prvsly_front_notify(&notification);
  return true;
}

/**
 * @brief A ROM Previous can't find: it stops.
 *
 * The screen and the log say which ROM is missing (`prvsly::MissingRomReason()`,
 * `prvsly::machine::Stop`).
 *
 * @param type The machine, `"NeXT Computer"` and the like.
 * @param imgname The ROM's path, as the setting names it; empty where the
 *        card holds no ROM of the machine's kind.
 * @param enabled Where `false` goes: for the machine's own ROM a flag of
 *        Previous's check, for a NeXTdimension board's its `bEnabled`;
 *        nothing for `nullptr`.
 */
void DlgMissing_Rom(const char *type, char *imgname, const char * /*defname*/, bool *enabled) {
  prvsly::TextLine line;
  prvsly::MissingRomReason({.machine = type, .path = imgname}, line);
  prvsly::machine::Stop(line.CString());
  if (enabled != nullptr) {
    *enabled = false;
  }
}

/**
 * @brief A folder Previous can't find: the one it names instead, which
 *        `previous.cfg` then names too (`NoteSettingsChanged()`).
 *
 * Previous asks for the NFS server's shared folder and the printer's output
 * folder, and names its home folder instead (`Paths_GetUserHome`), which
 * is the `root` setting's folder on the card here (`HOME` in
 * `front_end.cpp`). The log hears it.
 *
 * @param type What it is for: `"NFS shared"` or `"Printer output"`.
 * @param dirname The folder's path, `FILENAME_MAX` bytes, which becomes
 *        @p defname.
 * @param defname The one instead.
 */
void DlgMissing_Dir(const char *type, char *dirname, const char *defname) {
  prvsly::TextLine line;
  line << "the " << type << " folder " << dirname << " is not there, " << defname << " is used";
  prvsly_log(line.CString());
  prvsly::CopyText(defname, std::span{dirname, FILENAME_MAX});
  prvsly::machine::NoteSettingsChanged();
}

/**
 * @brief A disk image Previous can't find: that drive is left empty, in
 *        `previous.cfg` too (`NoteSettingsChanged()`).
 *
 * The log and a notification over the picture say which, the notification
 * naming the drive by its row in the Disks panel's list (`DriveRow()`).
 *
 * @param type The drive's kind: `"SCSI disk"`, `"MO disk"` or `"Floppy"`.
 * @param num Its number, from `0`.
 * @param imgname The image's path, emptied.
 * @param ins Where `false` goes: nothing is inserted.
 */
void DlgMissing_Disk(const char *type, int num, char *imgname, bool *ins, bool * /*wp*/) {
  prvsly::TextLine line;
  line << type << ' ' << num << ": " << imgname << " is not there";
  prvsly_log(line.CString());
  const prvsly_notification notification{
      .notice = PRVSLY_NOTICE_MISSING_DISK, .drive = DriveRow(type, num), .subject = imgname, .code = ""};
  prvsly_front_notify(&notification);
  *ins = false;
  *imgname = '\0';
  prvsly::machine::NoteSettingsChanged();
}

}  // extern "C"
