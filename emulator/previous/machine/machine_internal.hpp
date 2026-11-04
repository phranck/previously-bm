/**
 * @file machine_internal.hpp
 * @brief What the NeXT machine's files call of each other.
 *
 * `previous_run.cpp` starts and runs Previous, `front_end.cpp` keeps the
 * display, the menu and the waits, `requests.cpp` takes the requests,
 * `machine_settings.cpp` has Previous's settings and ROMs on the card,
 * `guest_zone.cpp` puts the Pi's time zone into the NeXT's disks, and
 * `dialog_calls.cpp` answers Previous's dialogs. Only the emulator's thread
 * calls these.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_MACHINE_INTERNAL_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_MACHINE_INTERNAL_HPP_

#include "emulator/previous/machine/front_calls.h"

namespace prvsly::machine {

/**
 * @brief Starts Previous with the settings in a file, which it writes back
 *        when they change, and runs the NeXT, switched off and on as it asks.
 *
 * `prvsly_next_main` calls it once the display and the sound are open
 * (`front_end.cpp`).
 *
 * @param config_file `previous.cfg`'s path, in the card's root folder.
 * @return Only when Previous can't go on: why, the first reason `Stop()`
 *         was given, `"Previous's log could not be started"`, or
 *         `"Previous stopped"` without one.
 */
const char *RunPrevious(const char *config_file);

/**
 * @brief Stops Previous: it can't go on.
 *
 * It logs `"Previous stops: "` and the reason, and stops the CPU; the run
 * then returns the first reason.
 *
 * @param why Why, for the log and the screen; the first reason stays,
 *        cut to `FILENAME_MAX` plus 79 characters (`kStopTextBytes` in
 *        `previous_run.cpp`).
 */
void Stop(const char *why);

/** @brief The choices Previous's settings are given before it starts: the
 *         ROMs on the card, no NeXTdimension, no dialog and no status bar of
 *         Previous's own, one screen of the NeXT's own, and the `sound`
 *         setting, `true` without it, as Previous's `bEnableSound`. First it
 *         keeps Previous's settings and `previous.cfg`'s text as read, so a
 *         save can tell what another writer changed in the file since. */
void StartupSettings();

/**
 * @brief Puts the Pi's time zone (the `timezone` setting) into the hard disks
 *        the NeXT starts from, so NeXTSTEP shows the time where the Pi is.
 *
 * It writes a fixed zone over the contents of `/private/etc/zoneinfo/localtime`
 * in each inserted hard disk image that is not write protected and has that
 * file (`guest_zone.cpp`); the log hears which disks it did, and which had no
 * such file. A zone chosen in NeXTSTEP is replaced by the Pi's at each call.
 * The images must not be open yet, so the run calls it once, before the NeXT
 * first starts.
 */
void ApplyGuestTimeZone();

/** @brief Notes that a setting of Previous's differs from `previous.cfg`, for
 *         `SaveSettingsIfChanged()`. Everything that changes a setting as the
 *         emulator starts calls it: the start's choices (`StartupSettings()`),
 *         a ROM found for a setting whose own is missing, and the answers to
 *         Previous's check of its files that empty a missing disk image or
 *         name another folder (`dialog_calls.cpp`). */
void NoteSettingsChanged();

/** @brief Saves Previous's settings in `previous.cfg` if a change was noted
 *         since the last save, and notes none after it; otherwise leaves the
 *         file alone, which also spares the card the write, about a second on
 *         a Pi 5. The run calls it after the start. Every save of Previous's
 *         settings keeps the keys another writer, such as the admin's
 *         `POST /api/machine`, changed in the file since Previous read or
 *         last wrote it, where Previous left them as they were. */
void SaveSettingsIfChanged();

/** @brief Takes up the requests that wait: first a start from a disk image,
 *         then a restart of the NeXT, which starts a NeXT that runs again and
 *         leaves the start of one that waits to be switched on to the run
 *         (`RunPrevious()`), then switching it off at once while it
 *         runs (`SwitchOffNow()`), then the Pi's restart or switching
 *         off, which while the NeXT runs presses its power key and waits
 *         for it to switch itself off (`FinishShutdown()`), and otherwise
 *         happens at once. The Pi's restart at once
 *         (`prvsly_next_request_restart_at_once()`) never asks the NeXT,
 *         and the log hears `"the Pi restarts at once, without the NeXT
 *         switching itself off"`. Where the wait for the NeXT runs out, switching
 *         the Pi off is dropped, and the log hears `"the NeXT did not switch
 *         itself off in time; the Pi stays on"`; a restart keeps waiting for
 *         the NeXT, and the log hears `"the NeXT did not switch itself off in
 *         time; the Pi still restarts once the NeXT is off"`. Each tick and
 *         each wait calls it (`front_end.cpp`). */
void HandleRequests();

/** @brief The NeXT has switched itself off: a request for the Pi that waited
 *         for it is done now, and the Pi switches off or restarts; nothing
 *         otherwise. The run calls it before it shows the message
 *         (`previous_run.cpp`). */
void FinishShutdown();

/**
 * @brief Whether the NeXT runs, switched on: from the run's start until it
 *        switches itself off, halts or Previous stops, and again once it
 *        starts again. Paused by the menu, it still runs.
 * @return `true` while it runs, `false` otherwise.
 */
bool NextRuns();

/** @brief Switches the NeXT off at once, as though it had switched itself
 *         off, without asking NeXTSTEP: what the NeXT had not written is
 *         lost. The requests take it up for the admin's stop of a NeXT whose
 *         screen shows nothing (`prvsly_next_request_switch_off()`); the log
 *         hears `"the NeXT is switched off at once, as asked"`, and the run
 *         then shows that the NeXT switched itself off. */
void SwitchOffNow();

/**
 * @brief Whether the Pi is asked to restart or switch off.
 * @return `true` if it is, `false` if not.
 */
bool PowerRequested();

/** @brief Pushes everything written to the NeXT's files out to the card,
 *         which may lose its power at any time: every C stream is flushed,
 *         and descriptors `3` to `29` are synced (`kFirstFile` and
 *         `kFilesWrittenOut` in `front_end.cpp`), which ends the wait of the
 *         writes noted so far (`core/next/file_sync.hpp`). The front end does
 *         it when those are due, when the NeXT stops, and before the Pi
 *         restarts or switches off. */
void WriteFilesOut();

/**
 * @brief Shows why the NeXT stopped (it switched itself off, or its CPU
 *        halted) and waits until it is to start again.
 *
 * The front end's own panel asks where it has one (`prvsly_front_stopped()`
 * in `front_calls.h`); otherwise the message waits for a key, and the menu
 * key opens the menu and then ends the wait too. A request ends it either
 * way. Afterwards the keys the NeXT held are let go and the requests are
 * taken up.
 *
 * @param stop Why: `PRVSLY_STOP_SWITCHED_OFF` or `PRVSLY_STOP_HALTED`.
 * @param text The message where the front end has no panel of its own.
 */
void WaitToRestart(enum prvsly_stop stop, const char *text);

/** @brief The front end's part of the emulator's 200 ticks a second: the
 *         network, the display, the menu, the files and the requests.
 *         `GuiEvent_EventHandler` calls it after the keyboard and the mouse
 *         (`front_end.cpp`). */
void Tick();

}  // namespace prvsly::machine

#endif  // PRVSLY_EMULATOR_PREVIOUS_MACHINE_MACHINE_INTERNAL_HPP_
