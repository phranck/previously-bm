/**
 * @file machine_internal.hpp
 * @brief What the NeXT machine's files call of each other.
 *
 * `previous_run.cpp` starts and runs Previous, `front_end.cpp` keeps the
 * display, the menu and the waits, `requests.cpp` takes the requests,
 * `machine_settings.cpp` has Previous's settings on the card,
 * `rom_settings.cpp` finds, sets and forgets the NeXT's ROMs there,
 * `guest_zone.cpp` puts the Pi's time zone into the NeXT's disks,
 * `settings_publication.cpp` publishes the settings for the admin, and
 * `dialog_calls.cpp` answers Previous's dialogs. Only the emulator's thread
 * calls these.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_MACHINE_INTERNAL_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_MACHINE_INTERNAL_HPP_

#include "emulator/previous/machine/disk_tally.hpp"
#include "emulator/previous/machine/front_calls.h"
#include "emulator/previous/machine/machine_rules.hpp"
#include "emulator/previous/machine/state.hpp"

#include <string_view>

#include <configuration.h>

namespace prvsly::machine {

/**
 * @brief Starts Previous with the settings in a file, which it writes back
 *        when they change, and runs the NeXT, switched off and on as it asks.
 *
 * `prvsly_next_main` calls it once the display and the sound are open
 * (`front_end.cpp`). A card without the file gets one with Previous's
 * defaults, but with the NeXT's Ethernet plugged in (`bEthernetConnected`)
 * and without the ROM monitor's window through the start (`bVerbose`, the
 * Startup panel's Show ROM Monitor); a file that is there keeps its values.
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
 *         ROMs on the card, the NeXTdimension's settings, no dialog and no
 *         status bar of Previous's own, one screen of the NeXT's own, and the `sound`
 *         setting, `true` without it, as Previous's `bEnableSound`. First it
 *         keeps Previous's settings and `previous.cfg`'s text as read, so a
 *         save can tell what another writer changed in the file since. */
void StartupSettings();

/**
 * @brief Puts the Pi's time zone (the `timezone` setting) into the hard disks
 *        the NeXT starts from while the switch `timezone_nextstep` is on, so
 *        NeXTSTEP shows the time where the Pi is.
 *
 * With the switch on, it points `/private/etc/zoneinfo/localtime` at
 * NeXTSTEP's own file of the zone, such as `GMT+1`, in each inserted hard
 * disk image that is not write protected and has both (`guest_zone.cpp`,
 * `next::SetNextZone()`), in place of a zone chosen in NeXTSTEP's
 * Preferences. No zone file's contents change, so the zone chosen before can
 * be chosen again. With it off, the default, NeXTSTEP keeps its own zone. The
 * log hears which disks took the Pi's zone, which kept their own, which have
 * no file of NeXTSTEP's for it, and which had no `localtime`.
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

/**
 * @brief Whether Previous's settings as they stand need the NeXT started
 *        again, against those `prvsly_next_settings_begin()` kept
 *        (`Change_DoNeedReset` in Previous's `change.c`, which logs the
 *        reason, such as `"machine type reset"`).
 * @return `true` where they do, `false` where they can be put into effect on
 *         a NeXT that runs.
 */
bool SettingsNeedRestart();

/** @brief Puts Previous's settings back as `prvsly_next_settings_begin()`
 *         kept them, undoing every change since. */
void RevertSettings();

/** @brief Keeps Previous's settings as they stand for the NeXT's next start,
 *         in place of any kept before, and puts the running NeXT's back as
 *         `prvsly_next_settings_begin()` kept them, so the NeXT that runs is
 *         not reset for them. `previous.cfg` is saved with them, and so is
 *         every later save until the NeXT starts with them
 *         (`TakeHeldSettings()`). The log hears `"the NeXT's new settings
 *         wait for its next start"`. */
void HoldSettings();

/** @brief Holds the settings `previous.cfg` holds now for the NeXT's next
 *         start, as `HoldSettings()` holds the Control Board's: the file is loaded
 *         over Previous's settings, given the start's own choices, as at
 *         Previous's start, and every ROM is forgotten (`ForgetRoms()`), as
 *         the admin's machine names none, so the machine starts on the card's
 *         ROM of its kind. The running NeXT's settings stay as they are. */
void HoldFileSettings();

/**
 * @brief Makes the settings held for the NeXT's next start Previous's own,
 *        to be put into effect with that start.
 * @return `true` where settings were held, which are then no longer;
 *         `false` where none were, and Previous's settings stay as they are.
 */
bool TakeHeldSettings();

/**
 * @brief The settings the NeXT starts with next.
 * @return Those held for its next start (`HoldSettings()`) where there are
 *         any, Previous's own (`ConfigureParams`) otherwise. A change to them
 *         is saved with the next save of the settings.
 */
CNF_PARAMS &NextStartSettings();

/** @brief Starts the NeXT, as switching it off and on does: with the settings
 *         held for its next start where there are any, put into effect with
 *         the start's one reset, and the log hears `"the NeXT starts with its
 *         new settings"`; with Previous's own otherwise
 *         (`prvsly_next_cold_reset()`). */
void StartNext();

/** @brief Asks for the NeXT to switch itself off and start again at once
 *         with the settings held for its next start (`HoldSettings()`): the
 *         next tick presses its power key while it runs, and NeXTSTEP shuts
 *         down. A NeXT that takes longer than
 *         `next::NextShutdown::kWaitSeconds` still starts with them once it
 *         has switched itself off. */
void RequestSettingsStart();

/** @brief Takes up the requests that wait: first a start from a disk image,
 *         then the drives and a NeXTdimension change, each through Previous's
 *         settings (`RequestDimension()`), then a start with the settings in
 *         `previous.cfg` (`prvsly_next_request_file_settings()`), which holds
 *         them (`HoldFileSettings()`) and asks for a start with them while the
 *         NeXT runs and for the Pi's restart while it doesn't, then a restart of the NeXT, which starts a NeXT that runs again and
 *         leaves the start of one that waits to be switched on to the run
 *         (`RunPrevious()`), both with the settings held for the NeXT's next
 *         start where there are any, then switching it off at once while it
 *         runs (`SwitchOffNow()`), then a start with the held settings once
 *         the NeXT has switched itself off (`RequestSettingsStart()`), which
 *         while it runs presses its power key and logs `"the NeXT is asked to
 *         switch itself off, and then it starts again with its new
 *         settings"`, then the Pi's restart or switching
 *         off, which while the NeXT runs presses its power key and waits
 *         for it to switch itself off (`FinishShutdown()`), and otherwise
 *         happens at once. The Pi's restart at once
 *         (`prvsly_next_request_restart_at_once()`) never asks the NeXT,
 *         and the log hears `"the Pi restarts at once, without the NeXT
 *         switching itself off"`. Where the wait for the NeXT runs out, switching
 *         the Pi off is dropped, and the log hears `"the NeXT did not switch
 *         itself off in time; the Pi stays on"`; a restart keeps waiting for
 *         the NeXT, and the log hears `"the NeXT did not switch itself off in
 *         time; the Pi still restarts once the NeXT is off"`; a start with
 *         the held settings keeps waiting as well, and the log hears `"the
 *         NeXT did not switch itself off in time; it still starts with its new
 *         settings once it is off"`. Each tick and each wait calls it
 *         (`front_end.cpp`). */
void HandleRequests();

/**
 * @brief The NeXT has switched itself off: a request that waited for it is
 *        done now. The Pi switches off or restarts for one of the Pi's; the
 *        NeXT is to start again at once for `RequestSettingsStart()`'s.
 *        The run calls it before it shows the message (`previous_run.cpp`).
 * @return `true` where the NeXT is to start again at once, with the settings
 *         held for it, without the message; `false` otherwise.
 */
bool FinishShutdown();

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

/**
 * @brief Whether a NeXTdimension change waits (`RequestDimension()`), which a
 *        wait takes up while the NeXT doesn't run (`prvsly_next_idle()`).
 * @return `true` if one does, `false` if not.
 */
bool DimensionRequested();

/**
 * @brief Whether a start with the settings in `previous.cfg` waits
 *        (`prvsly_next_request_file_settings()`), which a wait takes up while
 *        the NeXT doesn't run (`prvsly_next_idle()`).
 * @return `true` if one does, `false` if not.
 */
bool FileSettingsRequested();

/**
 * @brief Takes up a file placement the admin asked for
 *        (`prvsly_next_request_place()`) and publishes its outcome; the
 *        emulator's thread only.
 *
 * `HandleRequests()` calls it at each tick, and every round of a menu, a
 * message or a wait calls it too (`prvsly_next_idle()`), so a copy's last step
 * never waits for the NeXT to run or for a menu to close.
 */
void HandlePlacement();

/**
 * @brief Reads the counters the NeXT's speed and a NeXTdimension's i860's
 *        share are measured by, now (`previous_run.cpp`).
 *
 * The front end publishes one each tick and the log's report measures from
 * one to the next (`Tick()`). Only the emulator's thread may read them,
 * since the active board, whose i860's count it reads, is that thread's
 * (`i860_cpu_device::ActiveCyclesRun()`).
 *
 * @return The machine's microseconds (`host_get_counter()`), the m68k's
 *         cycles since the NeXT's last start (`nCyclesMainCounter`) and the
 *         real NeXT's clock (`nCpuFreq`), the active board's i860
 *         cycles, none without one, and its clock
 *         (`i860_cpu_device::kMegahertz`), and the NeXT's network: the frames
 *         between its Ethernet chip and SLiRP (`prvsly_next_network_read()`)
 *         and the chip (`prvsly_ethernet_read()`), which are that thread's
 *         too, the NeXT's disk work since the machine started
 *         (`ReadDiskTotals()`), and each profile kind's time since then
 *         (`prvsly_profile_total()`).
 */
SpeedReading ReadSpeed();

/**
 * @brief The NeXT's disk work since the machine started, as the front end
 *        adds it up (`front_end.cpp`); the emulator's thread alone reads it.
 * @return The reads and writes of its disk images and the SCSI waits
 *         Previous's model gave (`DiskTally::Totals()` in `disk_tally.hpp`).
 */
DiskTotals ReadDiskTotals();

/**
 * @brief Publishes the NeXT's settings and its display for the admin
 *        (`PublishSettings()`), where they differ from the last publication.
 *
 * The front end calls it each tick and each round of a wait (`Tick()`,
 * `prvsly_next_idle()`), so a change reaches the admin within a tick, and
 * never in the middle of a change or of a save that swaps Previous's settings
 * for a moment (`machine_settings.cpp`). The console's NeXTdimension is
 * Previous's (`nd_vram_for_slot()`, `nd_video_enabled()`), which only this
 * thread reads.
 */
void PublishSettingsIfChanged();

/** @brief Pushes everything written to the NeXT's files out to the card,
 *         which may lose its power at any time: every C stream is flushed,
 *         and descriptors `3` to `29` are synced. Only complete success ends
 *         the wait of the writes noted so far (`core/next/file_sync.hpp`).
 *         The front end does it when those are due, when the NeXT stops, and
 *         before the Pi restarts or switches off.
 * @return `true` after all required flush and sync operations succeed;
 *         `false` with pending writes kept for a retry. A power transition must
 *         not proceed with `false`. */
[[nodiscard]] bool WriteFilesOut();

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

/**
 * @brief Waits for the first start of a card Raspberry Pi Imager wrote to
 *        put its system's disk on the card, and sets the machine for it.
 *
 * The run calls it once its settings are loaded and before Previous checks
 * the ROM, which such a card holds only once the fetch has put it there. On a
 * card without a first start (`prvsly_first_start_read()` in
 * `host/first_start.h`) it does nothing. Otherwise the front end's own panel
 * shows how far the fetch is (`prvsly_front_first_start()` in
 * `front_calls.h`), or, without the memory for its picture, the wait goes on
 * unseen. A request to switch off or restart the Pi is taken up meanwhile.
 * Once the disk is on the card the machine becomes the NeXTstation that
 * starts from it (`SetFirstStartMachine()` in `next_settings.hpp`), which the
 * run then saves, and the log hears `"the first start set the NeXT to start
 * from "` and the disk.
 */
void RunFirstStart();

/**
 * @brief Whether the NeXT's screen shows NeXTSTEP's Power panel: the title
 *        `tests/pi/screens.json`'s `power_panel` names, anywhere on it
 *        (`prvsly_screen_parts.hpp`, made by `scripts/build/screen_parts.py`).
 *
 * It reads the whole frame buffer, so the requests look only every
 * `next::NextShutdown::kPanelLookSeconds` while the NeXT is asked to switch
 * itself off (`HandleRequests()`). The admin's state names the panel from the
 * front end's own look once a second (`ScreenOf()` in `shown_screen.hpp`),
 * which searches for the same title.
 *
 * @return `true` where it does; `false` where it does not, and without a
 *         display.
 */
bool PowerPanelShown();

/** @brief The front end's part of the emulator's 200 ticks a second: the
 *         speed's counters read and published for the admin
 *         (`ReadSpeed()`, `PublishSpeed()`), the network, the display and
 *         once a second what NeXTSTEP shows on it published with the run
 *         (`NoteScreen()`), the
 *         menu, the files, the log's report every 10 s, and the requests,
 *         and after a start they caused, the disk to start from looked for
 *         (`AskForStartDisk()`), and last the settings published where they
 *         changed (`PublishSettingsIfChanged()`).
 *         `GuiEvent_EventHandler` calls it after the keyboard and the mouse
 *         (`front_end.cpp`). */
void Tick();

/** @brief The front end's part of the four turns between two ticks, 1 ms of
 *         the NeXT's time apart: a frame shown where one is due and the
 *         display has taken the last one (`ShowDueFrame()` in
 *         `front_end.cpp`), so a due frame waits at most 1 ms of the NeXT's
 *         time rather than up to a tick's 5 ms. `Main_EventHandler()` calls
 *         it before it syncs the NeXT to real time (`previous_run.cpp`). */
void FrameTurn();

}  // namespace prvsly::machine

#endif  // PRVSLY_EMULATOR_PREVIOUS_MACHINE_MACHINE_INTERNAL_HPP_
