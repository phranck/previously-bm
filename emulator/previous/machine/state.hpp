/**
 * @file state.hpp
 * @brief Where the NeXT's run is, the dialog it waits in and which of the
 *        pictures a test waits for NeXTSTEP shows, the settings it starts
 *        with next and its display, whether the Control Board shows, how many
 *        notifications of each kind have been posted, and the counters the NeXT's speed is measured by with its network, readable
 *        without a screenshot.
 *
 * The front end owns the values and changes them only on the emulator's
 * thread. The admin reads them on its own core as structured data instead of
 * inferring them from pixels or from the log
 * (`interface/admin-utcp/system_routes.hpp`). The run, the settings and the
 * speed are each published whole through a seqlock
 * (`core/concurrency/seqlock.hpp`), so a reading names one moment, and the
 * admin never reads Previous's own settings (`ConfigureParams`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_STATE_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_STATE_HPP_

#include "core/next/next_dialog.hpp"
#include "core/next/next_screen.hpp"
#include "emulator/dimension/i860_faults.hpp"
#include "emulator/previous/host/ethernet_reading.h"
#include "emulator/previous/machine/disk_tally.hpp"
#include "emulator/previous/machine/front_calls.h"
#include "emulator/previous/machine/next_settings.hpp"
#include "emulator/previous/network/next_network.h"
#include "emulator/previous/profile/profile.h"

#include <array>
#include <cstdint>
#include <optional>

namespace prvsly::machine {

/**
 * @brief The NeXT's network at one reading: the frames between its Ethernet
 *        chip and SLiRP, and the chip itself.
 *
 * The emulator's thread takes it with each speed reading (`ReadSpeed()`), so
 * the admin's system state shows where a start that stops on its network
 * stopped. It changes with every frame, so the run state and its events leave
 * it out (`interface/admin-utcp/system_state.hpp`).
 */
struct NetworkReading {
  /// The frames since SLiRP last started (`prvsly_next_network_read()`);
  /// every field `0` and `false` by default.
  prvsly_network_reading slirp{};
  /// The chip (`prvsly_ethernet_read()`); every field `0` and `false` by
  /// default.
  prvsly_ethernet_reading chip{};
};

/**
 * @brief One reading of the counters by which the NeXT's speed and a
 *        NeXTdimension's i860's share of its clock are measured, with whether
 *        that i860 is halted and the faults it has taken.
 *
 * The emulator's thread takes one each tick (`ReadSpeed()` in
 * `machine_internal.hpp`) and publishes it for the admin (`PublishSpeed()`).
 * Between two readings, `SharesBetween()` in `machine_rules.hpp` works out
 * the speed and the share, which the log's speed line reports every 10 s and
 * a client of the admin's structured state works out the same way over any
 * span (`tests/pi/checks.py`). The admin's run state names the i860's halt
 * and faults, so an event reports each change (`interface/admin-utcp/system_state.hpp`).
 */
struct SpeedReading {
  /// The machine's time at the reading, in microseconds since it started
  /// (`host_get_counter()`, which is `prvsly_time()` rounded down to
  /// microseconds); `0` by default. It never goes back while the machine
  /// runs, and starts again from `0` when the machine restarts.
  std::uint64_t uptime_microseconds = 0;
  /// The cycles the NeXT's CPU, the m68k, has run since the NeXT's last cold
  /// reset (Previous's `nCyclesMainCounter`, which `CycInt_Reset()` sets back
  /// to `0` at each start); `0` by default.
  std::uint64_t m68k_cycles = 0;
  /// The real NeXT's clock the m68k's cycles are measured against, in MHz
  /// (Previous's `ConfigureParams.System.nCpuFreq`, such as `25` or `33`);
  /// `0` by default, which `SpeedFactor()` takes as the real machine's speed.
  int m68k_megahertz = 0;
  /// The cycles of its clock the active NeXTdimension's i860 has kept, run or
  /// rested (`i860_cpu_device::ActiveCyclesRun()`), which start again from
  /// `0` with a new board; none while no board is active, the default.
  std::optional<std::uint64_t> i860_cycles;
  /// The i860's clock its cycles are measured against, in MHz
  /// (`i860_cpu_device::kMegahertz`, `33`), with a board or without one; `0`
  /// by default.
  int i860_megahertz = 0;
  /// Whether the active board's i860 is halted (`i860_cpu_device::ActiveHalted()`): by a debugger's break
  /// (`MSG_DBG_BREAK`) until the i860's next reset, or by the emulator's pause where the i860 runs on the emulator's
  /// thread. `false` by default and while no board is active.
  bool i860_halted = false;
  /// The traps the active board's i860 has taken for a fault (`i860_cpu_device::ActiveFaults()`), which start again
  /// from none with a new board; none by default and while no board is active.
  dimension::I860Faults i860_faults{};
  /// The NeXT's network at the reading; as `NetworkReading` has it by
  /// default.
  NetworkReading network{};
  /// The NeXT's disk work since the machine started (`DiskTally` in
  /// `disk_tally.hpp`), which nothing resets, so the work between two
  /// readings is their difference; every total `0` by default.
  DiskTotals disk{};
  /// The time each kind of the profile took since the machine started
  /// (`prvsly_profile_total()`), in microseconds rounded down
  /// (`MicrosecondsOf()`), indexed by `prvsly_profile_kind` from
  /// `PRVSLY_PROFILE_FRAMES` to `PRVSLY_PROFILE_SLEEP`; every entry `0` by
  /// default.
  std::array<std::uint64_t, PRVSLY_PROFILE_KINDS> profile_microseconds{};
};

/**
 * @brief Where the NeXT's run is, apart from the dialog it waits in, as
 *        `previous_run.cpp` keeps it.
 */
struct RunProgress {
  /// Whether the NeXT runs, switched on (`NextRuns()` in
  /// `machine_internal.hpp`): `true` from its start until it switches itself
  /// off, halts or Previous stops, and again once it starts again; paused by
  /// the menu, it still runs. `false` at the start and by default.
  bool running = false;
  /// Whether Previous runs and can switch the NeXT on: `true` once the NeXT
  /// has started once, until Previous stops for good; `false` before and
  /// after, and by default.
  bool ready = false;
  /// How often the NeXT has started, a start being every cold reset: the
  /// first, each switching on after it switched itself off or halted, and
  /// each restart. From `0`, the default, before the first start up.
  unsigned starts = 0;
  /// When the NeXT last started, in seconds on `prvsly_time()`'s clock
  /// (`host/clock.h`); `0.0` before the first start and by default.
  double switched_on_at = 0.0;
};

/** @brief The NeXT's run at one moment, as the emulator's thread last published it. */
struct NextRun {
  /// Where the run is; as `RunProgress` has it by default.
  RunProgress progress{};
  /// The dialog the NeXT waits in; `next::Dialog::Starting`, a cold reset
  /// before the CPU's main run, at the start and by default.
  next::Dialog dialog = next::Dialog::Starting;
  /// Which of the pictures a test waits for NeXTSTEP shows, as the front end
  /// last saw it in the NeXT's picture (`NoteScreen()`);
  /// `next::Screen::Other`, neither, at the start, by default, and from each
  /// change of `progress` or `dialog` until the front end looks again.
  next::Screen screen = next::Screen::Other;
};

/**
 * @brief The NeXT's settings and its display as the admin's system state
 *        shows them, as the emulator's thread last published them.
 */
struct SettingsReading {
  /// The settings the NeXT starts with next (`ReadNextSettings()`); as
  /// `NextSettings` has them by default.
  NextSettings next{};
  /// Previous's screen mode (`ConfigureParams.Screen.nMode`); `0` by default.
  int mode = 0;
  /// The monitor the host displays (`ConfigureParams.Screen.nSingleModeSlot`):
  /// `0` for the CPU board's, `2`, `4` or `6` for a NeXTdimension's; `0` by
  /// default.
  int single_mode_slot = 0;
  /// The monitor NeXTSTEP uses as console
  /// (`ConfigureParams.Dimension.nConsoleSlot`), as `single_mode_slot`; `0`
  /// by default.
  int console_slot = 0;
  /// Whether the console's NeXTdimension has its video memory
  /// (`nd_vram_for_slot()` in Previous's `dimension.hpp`); `false` by default
  /// and without a board in the console's slot.
  bool dimension_present = false;
  /// Whether that memory may be displayed (`nd_video_enabled()`); `false` by
  /// default and without it.
  bool dimension_video_enabled = false;

  /**
   * @brief Whether two readings are the same.
   * @param other The other reading.
   * @return `true` if every part is the same in both.
   */
  bool operator==(const SettingsReading &other) const = default;
};

/**
 * @brief Publishes the NeXT's settings and its display, on the emulator's
 *        thread, which alone publishes.
 *
 * The emulator publishes them each tick and each round of a wait where they
 * changed (`PublishSettingsIfChanged()` in `machine_internal.hpp`), never in
 * the middle of a change or of a save that swaps Previous's settings for a
 * moment.
 *
 * @param reading The settings and the display now.
 */
void PublishSettings(const SettingsReading &reading);

/**
 * @brief The NeXT's settings and its display as the emulator's thread last
 *        published them; any thread.
 * @return Every part from one publication; the one `SettingsReading` has by
 *         default before the first. A read waits only while a publication is
 *         under way (`Seqlock::Read()`).
 */
[[nodiscard]] SettingsReading LatestSettings();

/**
 * @brief Maps the disk kind used by the existing start-disk check.
 * @param disk The kind reported by `MissingStartDisk()`.
 * @return The matching dialog value.
 */
[[nodiscard]] next::Dialog DialogOf(prvsly_start_disk disk);

/**
 * @brief Marks a start-disk check after a cold reset and before the CPU's main run.
 *
 * A missing-disk dialog may replace this state while the check waits. Leaving
 * the check returns to it until the CPU enters its main run.
 */
void NoteStartDiskCheck();

/**
 * @brief Changes the dialog the NeXT waits in and publishes the run with it,
 *        on the emulator's thread.
 *
 * The published screen is `next::Screen::Other` from then on, until the front
 * end looks at the NeXT's picture again (`NoteScreen()`): what it saw before
 * the change says nothing of the picture after it.
 *
 * @param dialog The new dialog value.
 */
void SetDialog(next::Dialog dialog);

/**
 * @brief Publishes where the NeXT's run is, with the dialog it waits in, on
 *        the emulator's thread, which alone publishes.
 *
 * `previous_run.cpp` calls it after each change of its run, so `LatestRun()`
 * never gives a moment the run was not in. The published screen is
 * `next::Screen::Other` from then on, as after `SetDialog()`.
 *
 * @param progress Where the run is now.
 */
void NoteRunProgress(const RunProgress &progress);

/**
 * @brief Notes which of the pictures a test waits for NeXTSTEP shows, and
 *        publishes the run with it where it differs from the one published,
 *        on the emulator's thread.
 *
 * The front end calls it once a second while the NeXT runs, with what it
 * finds in the NeXT's picture (`LookAtScreen()` in `front_end.cpp`).
 *
 * @param screen What the picture shows: `next::Screen::Workspace`,
 *        `next::Screen::PowerPanel`, or `next::Screen::Other` for neither.
 */
void NoteScreen(next::Screen screen);

/**
 * @brief The NeXT's run as the emulator's thread last published it; any thread.
 * @return The run, its progress, its dialog and its screen from one publication; the one
 *         `NextRun` has by default before the first publication. A read waits
 *         only while a publication is under way (`Seqlock::Read()`).
 */
[[nodiscard]] NextRun LatestRun();

/**
 * @brief Notes whether the Control Board shows, on the emulator's thread.
 *
 * The menu's turn (`RunMenu()` in `interface/f12/front/menu_run.hpp`) notes it
 * shown once its picture has taken the NeXT's place, and not shown as soon
 * as the picture is gone, however the menu closed: F12, Escape, Hide, an
 * action that closes it, or a request that waits.
 *
 * @param shown `true` while the menu's picture shows, `false` otherwise.
 */
void SetMenuShown(bool shown);

/**
 * @brief Whether the Control Board shows; any thread.
 * @return `true` while its picture takes the NeXT's place (`SetMenuShown()`);
 *         `false` otherwise, which includes the start and a menu that could
 *         not open for want of the memory for its picture.
 */
[[nodiscard]] bool MenuShown();

/**
 * @brief How many notifications of each kind the front end has posted over
 *        the NeXT's picture since the machine started (`prvsly_front_notify()`
 *        in `interface/f12/notification_front.cpp`).
 *
 * A post is counted whether or not it rewrites a notification that still
 * stands, and before the boot screen is gone, so a test reads from it whether
 * a notification came at all, also after its seconds are up. The counts start
 * from `0` with the machine and not with each start of the NeXT.
 */
struct NotificationCounts {
  /// The admin's notifications (`PRVSLY_NOTICE_ADMIN`): its address at the
  /// start (`admin_address`) and its claim code; `0` by default.
  unsigned admin = 0;
  /// The notifications of a drive without its disk
  /// (`PRVSLY_NOTICE_MISSING_DISK`); `0` by default.
  unsigned missing_disk = 0;
  /// Previous's own notifications (`PRVSLY_NOTICE_PREVIOUS`); `0` by default.
  unsigned previous = 0;
};

/**
 * @brief Counts one notification posted of the kind @p notice; any thread,
 *        though only the emulator's posts.
 * @param notice Its kind: `PRVSLY_NOTICE_ADMIN`, `PRVSLY_NOTICE_MISSING_DISK`
 *        or `PRVSLY_NOTICE_PREVIOUS`.
 */
void NoteNotificationPosted(prvsly_notice notice);

/**
 * @brief How many notifications of each kind have been posted
 *        (`NoteNotificationPosted()`); any thread.
 * @return The counts, each read on its own, so a post under way may show in
 *         one count before the next is read.
 */
[[nodiscard]] NotificationCounts NotificationsPosted();

/**
 * @brief Publishes a reading of the speed's counters as the latest, on the
 *        emulator's thread, which alone publishes.
 *
 * It takes no lock and never waits: the reading goes into a seqlock
 * (`prvsly::Seqlock` in `core/concurrency/seqlock.hpp`), so `LatestSpeed()`
 * can tell a whole reading from one it read while a publication was under
 * way, and read again. The front end publishes each tick (`Tick()` in
 * `machine_internal.hpp`), so the latest reading is a few milliseconds old
 * while the NeXT runs; while the NeXT is paused or waits, as for the menu,
 * it is the last one before that, and its own time says when it was taken.
 *
 * @param reading The reading (`ReadSpeed()` in `machine_internal.hpp`).
 */
void PublishSpeed(const SpeedReading &reading);

/**
 * @brief The latest reading `PublishSpeed()` published; any thread.
 * @return The reading, every field of it from one publication; none before
 *         the first publication. A read waits only while a publication is
 *         under way (`Seqlock::Read()`).
 */
[[nodiscard]] std::optional<SpeedReading> LatestSpeed();

}  // namespace prvsly::machine

#endif  // PRVSLY_EMULATOR_PREVIOUS_MACHINE_STATE_HPP_
