/**
 * @file status_bar.cpp
 * @brief Previous's status bar calls.
 *
 * Previous's SDL front end draws a bar below the NeXT's display with the
 * drives' lights and Previous's messages. Here the display is the NeXT's
 * alone: the lights are not shown, and the messages go to the log. Only
 * the calls something that is built makes are here.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/text/text_line.hpp"
#include "host/log.h"

#include <cstdint>

#include <statusbar.h>

namespace {

/// What the log puts before each of Previous's messages: `"Previous: "`, so
/// a line reads as `"Previous: Inserting floppy disk"`.
constexpr const char *kMessagePrefix = "Previous: ";

}  // namespace

extern "C" {

/** @brief Nothing: the drives' lights are not shown. Previous blinks one
 *         for the floppy, the magneto-optical drive and the network
 *         (`floppy.c`, `mo.c`, `ethernet.c`). */
void Statusbar_BlinkLed(drive_index_t /*drive*/) {}

/** @brief Nothing: the system's light is not shown, on or off. */
void Statusbar_SetSystemLed(bool /*state*/) {}

/** @brief Nothing: the DSP's light is not shown, on or off. Previous's DSP
 *         sets it (`dsp/dsp.c`, `dsp/dsp_core.c`). */
void Statusbar_SetDspLed(bool /*state*/) {}

/** @brief Nothing: there is no bar to update. Previous calls it as it
 *         applies a change of its settings (`change.c`). */
void Statusbar_UpdateInfo() {}

/**
 * @brief Writes a message of Previous's to the log.
 *
 * Previous's drives, printer and screenshots send their messages here, such
 * as `"Inserting floppy disk"` or `"Cannot open SCSI disk"` (`floppy.c`,
 * `mo.c`, `scsi.c`, `printer.c`, `grab.c`), and so does
 * `Screen_StatusbarMessage()`. The log line is cut to `255` characters, as
 * every `prvsly::TextLine` is.
 *
 * @param msg The message, after `kMessagePrefix`; nothing for `NULL` or an
 *        empty one.
 */
void Statusbar_AddMessage(const char *msg, uint32_t /*msecs*/) {
  if (msg == nullptr || *msg == '\0') {
    return;
  }
  prvsly::TextLine line;
  line << kMessagePrefix << msg;
  prvsly_log(line.CString());
}

}  // extern "C"
