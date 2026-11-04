/**
 * @file dialog_calls.cpp
 * @brief Previous's dialogs, answered without one.
 *
 * Previous's SDL front end has settings dialogs of its own
 * (`src/gui-sdl/dlg*.c`); here the menu has what they do. What Previous asks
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

#include "core/text/copy_text.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/front_calls.h"
#include "emulator/previous/machine/machine_internal.hpp"
#include "host/log.h"

#include <cstdio>
#include <span>

// Previous's headers here declare C functions without saying so.
extern "C" {
#include <dialog.h>
}

extern "C" {

/**
 * @brief Previous's settings dialog, which is the menu here: nothing changes.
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
  prvsly_front_notify(text);
  return true;
}

/**
 * @brief A ROM Previous can't find: it stops.
 *
 * The screen and the log say `"No ROM for the "`, the machine and the path
 * (`prvsly::machine::Stop`).
 *
 * @param type The machine, `"NeXT Computer"` and the like.
 * @param imgname The ROM's path, as the setting names it.
 * @param enabled Where `false` goes: for the machine's own ROM a flag of
 *        Previous's check, for a NeXTdimension board's its `bEnabled`;
 *        nothing for `nullptr`.
 */
void DlgMissing_Rom(const char *type, char *imgname, const char * /*defname*/, bool *enabled) {
  prvsly::TextLine line;
  line << "No ROM for the " << type << ": " << imgname << " is not there";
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
 * The log and a notification over the picture say which.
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
  prvsly_front_notify(line.CString());
  *ins = false;
  *imgname = '\0';
  prvsly::machine::NoteSettingsChanged();
}

}  // extern "C"
