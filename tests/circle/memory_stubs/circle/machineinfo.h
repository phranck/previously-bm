/**
 * @file machineinfo.h
 * @brief Stands in for Circle's machine info in `tests/circle/memory_sizes_test`.
 *
 * `CMemorySystem::SetupHighMem()` takes the board's RAM size from
 * `CMachineInfo`, which Circle reads from the board's revision code. The
 * stand-in reports the size `g_nRamMegabytes` holds, so the test runs
 * through the boards' sizes.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_MEMORY_STUBS_MACHINEINFO_H_
#define PRVSLY_TESTS_CIRCLE_MEMORY_STUBS_MACHINEINFO_H_

/// The board's RAM in MB, as Circle's `GetRAMSize()` reports it from the revision code; `0` at the start, which
/// Circle reports on an error. The test sets it before each `CMemorySystem` it makes.
inline unsigned g_nRamMegabytes = 0;

/** @brief Circle's machine info, reporting only the RAM size. */
class CMachineInfo {
public:
  /**
   * @brief The one machine info, as Circle's `Get()` gives it.
   * @return It.
   */
  static CMachineInfo *Get() {
    static CMachineInfo info;
    return &info;
  }

  /**
   * @brief The board's RAM.
   * @return `g_nRamMegabytes`.
   */
  unsigned GetRAMSize() const { return g_nRamMegabytes; }

  /**
   * @brief The board's RAM, as Circle reads it before the machine info exists.
   * @return `g_nRamMegabytes`.
   */
  static unsigned GetRAMSizeEarly() { return g_nRamMegabytes; }
};

#endif  // PRVSLY_TESTS_CIRCLE_MEMORY_STUBS_MACHINEINFO_H_
