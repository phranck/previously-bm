/**
 * @file frame_walk.hpp
 * @brief The walk along a stack's frame records, which gives a sample the callers of the function it found.
 *
 * A function that keeps a frame record has two 64-bit words on its stack, and its frame pointer points at them:
 * the frame pointer of its caller, and the address it returns to. The records of the functions that called one
 * another so form a chain toward higher addresses, and the walk follows it from the innermost record outward.
 *
 * The walk runs in an interrupt and reads memory at addresses it found in memory, so it reads a record only
 * where it was told it may, and ends at the first one that cannot be a record: one that is not aligned as a stack
 * is, that lies outside the bounds, or that is not above the one before it. A frame pointer may hold anything,
 * because a function need not keep a record and may use the register for something else.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PROFILER_FRAME_WALK_HPP_
#define PRVSLY_CORE_PROFILER_FRAME_WALK_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::profiler {

/// The 64-bit words of a frame record: `2`, the caller's frame pointer and the return address.
inline constexpr std::size_t kFrameRecordWords = 2;
/// The bytes of a frame record: `16`. A stack is aligned to them, and so is every record on it.
inline constexpr std::uintptr_t kFrameRecordBytes = kFrameRecordWords * sizeof(std::uint64_t);
/// The word of a frame record that holds the caller's frame pointer: `0`.
inline constexpr std::size_t kCallerFrameWord = 0;
/// The word of a frame record that holds the address its function returns to: `1`.
inline constexpr std::size_t kReturnAddressWord = 1;

/** @brief The memory a walk may read frame records in. */
struct WalkBounds {
  /// The lowest address a frame record may have; `0` by default.
  std::uintptr_t lowest = 0;
  /// The address after the last byte a frame record may reach; `0` by default, which lets a walk read nothing.
  std::uintptr_t end = 0;
};

/**
 * @brief Whether a walk may read a frame record at an address.
 * @param record The address.
 * @param bounds The memory the walk may read.
 * @return `true` if the address is a multiple of `kFrameRecordBytes` and the record's bytes lie within the bounds.
 */
constexpr bool IsFrameRecord(std::uintptr_t record, WalkBounds bounds) {
  return record % kFrameRecordBytes == 0 && record >= bounds.lowest && record < bounds.end &&
         bounds.end - record >= kFrameRecordBytes;
}

/**
 * @brief Reads the return addresses along a chain of frame records.
 * @param record The innermost frame record's address, as the interrupted function's frame pointer gave it; any
 *        value.
 * @param bounds The memory the walk may read. Every address within it has to be readable.
 * @param addresses Where the return addresses go, the innermost first; its size is the most the walk reads.
 * @return How many it wrote. The walk ends once `addresses` is full, or at a record `IsFrameRecord()` refuses.
 *         A record whose caller's frame pointer is not above it is the last one read, so a chain that leads
 *         back into itself ends.
 */
inline std::size_t WalkFrames(std::uintptr_t record, WalkBounds bounds, std::span<std::uint32_t> addresses) {
  std::size_t found = 0;
  while (found < addresses.size() && IsFrameRecord(record, bounds)) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast,performance-no-int-to-ptr): a frame pointer is an address, and IsFrameRecord() found its record readable
    const std::span<const std::uint64_t, kFrameRecordWords> words(reinterpret_cast<const std::uint64_t *>(record),
                                                                  kFrameRecordWords);
    addresses[found] = static_cast<std::uint32_t>(words[kReturnAddressWord]);
    ++found;
    if (words[kCallerFrameWord] <= record) {
      break;
    }
    record = static_cast<std::uintptr_t>(words[kCallerFrameWord]);
  }
  return found;
}

}  // namespace prvsly::profiler

#endif  // PRVSLY_CORE_PROFILER_FRAME_WALK_HPP_
