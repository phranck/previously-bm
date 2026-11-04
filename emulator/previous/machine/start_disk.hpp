/**
 * @file start_disk.hpp
 * @brief Whether a drive holds the disk the NeXT is set to start from.
 *
 * A NeXT set to start from SCSI Disk, Optical Disk or Floppy Disk while no
 * drive of that kind holds a disk waits in its ROM for one and then stops at
 * `NeXT>`: with ROM 1.0 (v41) `boot sd(0,0,0)` stands for about 60 seconds
 * before `no SCSI disk` (P121). The run asks this after each start's reset,
 * before the CPU runs, and shows a message in place of that wait
 * (`AskForStartDisk()` in `front_end.cpp`).
 *
 * Any drive of the kind counts, whichever the ROM tries first, so the message
 * shows only where none of them can hold the disk. A disk image that is set
 * but missing on the card leaves its drive empty (`DlgMissing_Disk` in
 * `dialog_calls.cpp`), and counts as no disk.
 *
 * Pure, so `start_disk_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_START_DISK_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_START_DISK_HPP_

#include "core/next/next_choices.hpp"
#include "emulator/previous/machine/front_calls.h"
#include "emulator/previous/machine/next_settings.hpp"

#include <optional>

namespace prvsly::machine {

/**
 * @brief Whether a drive holds a disk the NeXT can start from.
 * @param drive The drive, as the Disks panel lists it.
 * @return `true` where a disk is in it and the drive is there: a SCSI target
 *         of any kind, an optical or floppy drive connected; `false` for an
 *         empty drive, and for a disk in a SCSI target of no kind or in a
 *         drive not connected, which the NeXT doesn't see.
 */
[[nodiscard]] bool HoldsDisk(const DriveSettings &drive);

/**
 * @brief The disk the NeXT is set to start from, where no drive holds it.
 * @param start What the NeXT starts from.
 * @param drives The drives, in the Disks panel's order (`Drives`).
 * @return `PRVSLY_START_DISK_SCSI` for `next::BootDevice::ScsiDisk` where no
 *         SCSI target holds a disk (`HoldsDisk()`),
 *         `PRVSLY_START_DISK_OPTICAL` for `OpticalDisk` where no optical
 *         drive does, `PRVSLY_START_DISK_FLOPPY` for `FloppyDisk` where the
 *         floppy drive doesn't; none where a drive of the kind holds one, and
 *         for the ROM monitor and the network, which need no disk.
 */
[[nodiscard]] std::optional<prvsly_start_disk> MissingStartDisk(next::BootDevice start, const Drives &drives);

/**
 * @brief Which of the NeXT's starts the disk was last looked for at.
 *
 * Every cold reset starts the NeXT and is counted (`prvsly_next_starts()`):
 * the run's own, and those the menu, a setting or a request causes while the
 * NeXT runs (`prvsly_next_settings_apply()`, `HandleRequests()`). The front
 * end's tick asks after each one it has not looked at yet, before the CPU
 * runs again (`AskForStartDisk()` in `front_end.cpp`).
 */
class StartWatch {
public:
  /**
   * @brief Whether the disk has not been looked for at a start.
   * @param starts The starts so far (`prvsly_next_starts()`).
   * @return `true` where they differ from those `Looked()` was last told,
   *         as after a start since; `false` where they are the same.
   */
  [[nodiscard]] bool Unlooked(unsigned starts) const { return starts != m_nLooked; }

  /**
   * @brief Notes that the disk was looked for at a start.
   * @param starts The starts so far.
   */
  void Looked(unsigned starts) { m_nLooked = starts; }

private:
  /// The starts when the disk was last looked for; `0`, before the first
  /// start, at the beginning.
  unsigned m_nLooked = 0;
};

}  // namespace prvsly::machine

#endif  // PRVSLY_EMULATOR_PREVIOUS_MACHINE_START_DISK_HPP_
