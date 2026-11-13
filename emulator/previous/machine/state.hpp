/**
 * @file state.hpp
 * @brief The dialog the NeXT is waiting in, whether the F12 menu shows, and
 *        the counters the NeXT's speed is measured by, readable without a
 *        screenshot.
 *
 * The front end owns the values and changes them only on the emulator's
 * thread. The admin reads them as structured data instead of inferring them
 * from pixels or from the log (`interface/admin-utcp/system_routes.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_STATE_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_STATE_HPP_

#include "emulator/dimension/i860_faults.hpp"
#include "emulator/previous/machine/front_calls.h"

#include <cstdint>
#include <optional>
#include <string_view>

namespace prvsly::machine {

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
};

/** @brief What currently waits for a person or for NeXTSTEP to finish starting. */
enum class Dialog {
  Starting,             ///< A cold reset has occurred and the CPU has not entered its main run yet.
  None,                 ///< No dialog is waiting for a person.
  NoStartDiskScsi,      ///< No SCSI drive holds the selected start disk.
  NoStartDiskOptical,   ///< No optical drive holds the selected start disk.
  NoStartDiskFloppy,    ///< No floppy drive holds the selected start disk.
  SwitchedOff,          ///< The NeXT switched itself off.
  Halted,               ///< The CPU halted.
  Stopped,              ///< Previous stopped for another reason.
};

/**
 * @brief Maps the disk kind used by the existing start-disk check.
 * @param disk The kind reported by `MissingStartDisk()`.
 * @return The matching dialog value.
 */
[[nodiscard]] Dialog DialogOf(prvsly_start_disk disk);

/**
 * @brief Returns the current dialog, which the emulator's thread writes and the admin reads atomically.
 * @return The dialog value; `Dialog::Starting` after a cold reset and before the CPU's main run.
 */
[[nodiscard]] Dialog CurrentDialog();

/**
 * @brief Marks a start-disk check after a cold reset and before the CPU's main run.
 *
 * A missing-disk dialog may replace this state while the check waits. Leaving
 * the check returns to it until the CPU enters its main run.
 */
void NoteStartDiskCheck();

/**
 * @brief Changes the current dialog on the emulator's thread.
 * @param dialog The new dialog value.
 */
void SetDialog(Dialog dialog);

/**
 * @brief Gives the stable machine-readable name of a dialog.
 * @param dialog The dialog value.
 * @return Its name, such as `no_start_disk_scsi`; an empty view for an unknown value.
 */
[[nodiscard]] std::string_view DialogName(Dialog dialog);

/**
 * @brief Notes whether the F12 menu shows, on the emulator's thread.
 *
 * The menu's turn (`RunMenu()` in `interface/f12/menu_run.hpp`) notes it
 * shown once its picture has taken the NeXT's place, and not shown as soon
 * as the picture is gone, however the menu closed: F12, Escape, Hide, an
 * action that closes it, or a request that waits.
 *
 * @param shown `true` while the menu's picture shows, `false` otherwise.
 */
void SetMenuShown(bool shown);

/**
 * @brief Whether the F12 menu shows; any thread.
 * @return `true` while its picture takes the NeXT's place (`SetMenuShown()`);
 *         `false` otherwise, which includes the start and a menu that could
 *         not open for want of the memory for its picture.
 */
[[nodiscard]] bool MenuShown();

/**
 * @brief Publishes a reading of the speed's counters as the latest, on the
 *        emulator's thread, which alone publishes.
 *
 * It takes no lock. Each field goes into an atomic of its own between two
 * steps of a count of publications, so `LatestSpeed()` can tell a whole
 * reading from one it read while a publication was under way, and read
 * again. The front end publishes each tick (`Tick()` in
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
 *         the first publication, and none where `kSpeedReadAttempts` reads
 *         in a row (in `state.cpp`) each overlapped a publication, which
 *         happens only where the emulator's thread stopped in the middle of
 *         one.
 */
[[nodiscard]] std::optional<SpeedReading> LatestSpeed();

}  // namespace prvsly::machine

#endif  // PRVSLY_EMULATOR_PREVIOUS_MACHINE_STATE_HPP_
