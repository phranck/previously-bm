/**
 * @file stub.hpp
 * @brief Circle's interfaces as circle-newlib's host test needs them: a scheduler and a USB host that
 *        count the glue's calls, and a console whose input the test sets.
 */

#ifndef PRVSLY_PATCHES_CIRCLE_NEWLIB_CIRCLE_STUB_HPP_
#define PRVSLY_PATCHES_CIRCLE_NEWLIB_CIRCLE_STUB_HPP_

#include <cstddef>

/** @brief The byte the console hands a read once it has input: `'x'`. */
inline constexpr char kConsoleInput = 'x';

/**
 * @brief The console behind circle-newlib's standard input: it has no input for as many reads as the
 *        test sets, then one byte for each read, and it counts its plug and play updates.
 */
class CConsole {
 public:
  /**
   * @brief Sets how many reads find no input before one does.
   * @param count The reads that return `0` from now on; `0`, the start, gives the next read its byte.
   */
  void SetEmptyReads(unsigned count) { m_nEmptyReads = count; }

  /**
   * @brief Reads one byte once the empty reads are used up.
   * @param buffer Where the byte goes; it has room for one byte or more.
   * @param count The room in @p buffer, of which one byte is used.
   * @return `0` for each empty read `SetEmptyReads()` set, then `1` with `kConsoleInput` in @p buffer.
   */
  int Read(void *buffer, [[maybe_unused]] std::size_t count) {
    if (m_nEmptyReads > 0) {
      --m_nEmptyReads;
      return 0;
    }
    *static_cast<char *>(buffer) = kConsoleInput;
    return 1;
  }

  /**
   * @brief Discards no output because the console's output is not exercised.
   * @param buffer The unwritten source.
   * @param count The unwritten byte count.
   * @return `-1` because this stand-in writes nowhere.
   */
  int Write([[maybe_unused]] const void *buffer, [[maybe_unused]] std::size_t count) { return -1; }

  /** @brief Counts the update; the stand-in has no USB keyboard to find. */
  void UpdatePlugAndPlay() { ++m_nPlugAndPlayUpdates; }

  /** @return How often the console's plug and play was updated since it was made; `0` at the start. */
  unsigned PlugAndPlayUpdates() const { return m_nPlugAndPlayUpdates; }

 private:
  /// The reads that still find no input; `0` at the start.
  unsigned m_nEmptyReads = 0;
  /// The updates counted by `UpdatePlugAndPlay()`; `0` at the start, and it only goes up.
  unsigned m_nPlugAndPlayUpdates = 0;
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

/**
 * @brief The USB controller the glue finds: it counts each plug and play update.
 *
 * On the Pi core 0 updates USB plug and play, and the emulator's core calls the glue, so the host
 * test reads the count to check that a glue call left it alone (`glue_test.cpp`).
 */
class CUSBController {
 public:
  /** @return `true`, a change of the devices, so a caller would update its console as well; the call is counted. */
  bool UpdatePlugAndPlay() {
    ++m_nUpdates;
    return true;
  }

  /** @return How often plug and play was updated since the program started; `0` at the start. */
  unsigned Updates() const { return m_nUpdates; }

 private:
  /// The updates counted by `UpdatePlugAndPlay()`; `0` at the start, and it only goes up.
  unsigned m_nUpdates = 0;
};

/** @brief The USB host interface circle-newlib's host glue finds: active, as on the Pi. */
class CUSBHCIDevice {
 public:
  /** @return `true`, as on the Pi, where Circle's USB host runs before the emulator starts. */
  static bool IsActive() { return true; }

  /** @return The one controller, which lives as long as the test program. */
  static CUSBController *Get() {
    static CUSBController controller;
    return &controller;
  }
};

#endif
