/**
 * @file stub.hpp
 * @brief Circle interfaces that circle-newlib's FatFs host test does not exercise.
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
  int Read(void *buffer, std::size_t count) { return -1; }

  /**
   * @brief Discards no output because the console glue is not exercised.
   * @param buffer The unwritten source.
   * @param count The unwritten byte count.
   * @return `-1` because this stand-in has no console.
   */
  int Write(const void *buffer, std::size_t count) { return -1; }

  /** @brief Leaves the absent console's plug-and-play state unchanged. */
  void UpdatePlugAndPlay() {}
};

/** @brief The inactive scheduler used by circle-newlib's host glue. */
class CScheduler {
 public:
  /** @return `false`, because the host test has no Circle scheduler. */
  static bool IsActive() { return false; }

  /** @return `nullptr`, matching the inactive scheduler. */
  static CScheduler *Get() { return nullptr; }

  /** @brief Performs no scheduling in the single-threaded host test. */
  void Yield() {}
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
