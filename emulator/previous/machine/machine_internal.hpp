/**
 * @file machine_internal.hpp
 * @brief What the NeXT machine's files call of each other.
 *
 * `previous_run.cpp` starts and runs Previous, `front_end.cpp` keeps the
 * display, the menu and the waits, `requests.cpp` takes the requests,
 * `machine_settings.cpp` has Previous's settings on the card,
 * `rom_settings.cpp` finds, sets and forgets the NeXT's ROMs there,
 * `guest_zone.cpp` puts the Pi's time zone into the NeXT's disks, and
 * `dialog_calls.cpp` answers Previous's dialogs. Only the emulator's thread
 * calls these.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_MACHINE_INTERNAL_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_MACHINE_INTERNAL_HPP_

#include "emulator/previous/machine/front_calls.h"
#include "emulator/previous/machine/machine_rules.hpp"

#include <string_view>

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

/** @brief Forgets every ROM, as the admin does when a machine is chosen
 *         (`prvsly::ForgetRoms()`): each kind's setting names none
 *         (`SetRom()`), the card's ROM of its kind is found for it
 *         (`prvsly_next_find_roms()`), and the next save takes every ROM key
 *         out of `previous.cfg` with `prvsly::ForgetRoms()`, unless a ROM is
 *         chosen before it (`SetRom()`). So a machine chosen starts on the ROM
 *         of its kind rather than on one another machine was given.
 *         `WriteNextSettings()` calls it for a machine changed. */
void ForgetRoms();

/**
 * @brief Sets the ROM a kind of machine starts from, in Previous's setting
 *        for it; the next save names it in `previous.cfg`, which a machine
 *        chosen before (`ForgetRoms()`) then leaves as well.
 * @param kind The kind (`RomKindOf()` of the machine).
 * @param path The ROM's path as Previous's settings hold it, from the card's
 *        root; `""` for none, which `prvsly_next_find_roms()` gives the card's
 *        ROM of the kind. Past `FILENAME_MAX` bytes less one it is cut.
 */
void SetRom(RomKind kind, std::string_view path);

/**
 * @brief The ROM a kind of machine starts from, as Previous's setting for it
 *        names it.
 * @param kind The kind.
 * @return Its path; empty for none. Valid until the setting changes.
 */
std::string_view RomOf(RomKind kind);

/**
 * @brief The newest ROM of a kind on the card, from the last
 *        `prvsly_next_find_roms()`, which a machine of the kind is given when
 *        it is chosen.
 * @param kind The kind.
 * @return Its path; empty for none. Valid until the ROMs are found again.
 */
std::string_view FoundRomOf(RomKind kind);

/**
 * @brief Whether a machine chosen since the last save asks for the ROM keys
 *        to go from `previous.cfg` (`ForgetRoms()`); asking answers it, so
 *        the next asks `false` until a machine is chosen again.
 * @return `true` once, after `ForgetRoms()` without a `SetRom()` since;
 *         `false` otherwise.
 */
bool TakeRomsToForget();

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
 * The front end's own panel asks (`prvsly_front_stopped()` in
 * `front_calls.h`); without the memory for its picture the wait is for a
 * key, and the menu key opens the menu and then ends the wait too. A request
 * ends it either way. Afterwards the keys the NeXT held are let go and the
 * requests are taken up.
 *
 * @param stop Why: `PRVSLY_STOP_SWITCHED_OFF` or `PRVSLY_STOP_HALTED`.
 */
void WaitToRestart(enum prvsly_stop stop);

/**
 * @brief Says where no drive holds the disk the NeXT is set to start from
 *        (`MissingStartDisk()` in `start_disk.hpp`), and waits until it is
 *        to start.
 *
 * It runs after each start's reset, before the CPU runs, in place of the
 * minute the NeXT's ROM would wait for the disk: the run calls it at the
 * first start and after a stop, and the tick after a start the menu, a
 * setting or a request caused while the NeXT ran (`StartWatch` in
 * `start_disk.hpp`). The NeXT is paused meanwhile. The front end's own panel asks (`prvsly_front_no_start_disk()`
 * in `front_calls.h`): Start NeXT starts the NeXT as it is set, and after the
 * menu closed or a request the requests are taken up and the disk is looked
 * for again. A panel without the memory for its picture, and a start device
 * with its disk, start the NeXT at once. Each time the disk is missing, the
 * log hears
 * `"no drive holds the disk the NeXT is set to start from"`.
 */
void AskForStartDisk();

/** @brief The front end's part of the emulator's 200 ticks a second: the
 *         network, the display, the menu, the files and the requests, and
 *         after a start they caused, the disk to start from looked for
 *         (`AskForStartDisk()`).
 *         `GuiEvent_EventHandler` calls it after the keyboard and the mouse
 *         (`front_end.cpp`). */
void Tick();

}  // namespace prvsly::machine

#endif  // PRVSLY_EMULATOR_PREVIOUS_MACHINE_MACHINE_INTERNAL_HPP_
