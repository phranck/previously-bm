/**
 * @file stub.hpp
 * @brief Circle's interfaces as circle-newlib's FatFs host test needs them: a scheduler that counts
 *        its entries, and a console and a USB host the test does not exercise.
 */

#ifndef PRVSLY_PATCHES_CIRCLE_NEWLIB_CIRCLE_STUB_HPP_
#define PRVSLY_PATCHES_CIRCLE_NEWLIB_CIRCLE_STUB_HPP_

#include <cstddef>

/** @brief The console calls made by circle-newlib's unused console glue. */
class CConsole {
 public:
  /**
   * @brief Reports that no console input is available.
   * @param buffer The unread destination.
   * @param count The unread byte count.
   * @return `-1` because this stand-in has no console.
   */
  int Read([[maybe_unused]] void *buffer, [[maybe_unused]] std::size_t count) { return -1; }

  /**
   * @brief Discards no output because the console glue is not exercised.
   * @param buffer The unwritten source.
   * @param count The unwritten byte count.
   * @return `-1` because this stand-in has no console.
   */
  int Write([[maybe_unused]] const void *buffer, [[maybe_unused]] std::size_t count) { return -1; }

  /** @brief Leaves the absent console's plug-and-play state unchanged. */
  void UpdatePlugAndPlay() {}
};

/**
 * @brief The scheduler circle-newlib's host glue finds: active, as on the Pi, and counting each entry.
 *
 * On the Pi only core 0 may enter Circle's scheduler, and the emulator's core calls the glue, so the
 * host test reads the count to check that a glue call stayed out (`glue_test.cpp`).
 */
class CScheduler {
 public:
  /** @return `true`, as on the Pi, where Circle's scheduler runs before the first file is closed. */
  static bool IsActive() { return true; }

  /** @return The one scheduler, which lives as long as the test program. */
  static CScheduler *Get() {
    static CScheduler scheduler;
    return &scheduler;
  }

  /** @brief Counts the entry; the host test has no task to switch to. */
  void Yield() { ++m_nYields; }

  /** @return How often the glue entered the scheduler since the program started; `0` at the start. */
  unsigned Yields() const { return m_nYields; }

 private:
  /// The entries counted by `Yield()`; `0` at the start, and it only goes up.
  unsigned m_nYields = 0;
};

/** @brief The absent USB controller used by the unused console glue. */
class CUSBController {
 public:
  /** @return `false`, because no USB device changes in the host test. */
  bool UpdatePlugAndPlay() { return false; }
};

/** @brief The inactive USB host interface used by circle-newlib's host glue. */
class CUSBHCIDevice {
 public:
  /** @return `false`, because the host test has no Circle USB host. */
  static bool IsActive() { return false; }

  /** @return `nullptr`, matching the inactive USB host. */
  static CUSBController *Get() { return nullptr; }
};

#endif
