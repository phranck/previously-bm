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
 * The walk also ends at a record whose return address is not an instruction of the kernel's code, and keeps no
 * such address. The outermost record holds one where its function was entered by a jump rather than a call, as
 * the first function on a core's stack is. Its link register then still holds what the code before it left there.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PROFILER_FRAME_WALK_HPP_
#define PRVSLY_CORE_PROFILER_FRAME_WALK_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::profiler {

/** @brief A frame record as a function keeps it on its stack: two 64-bit words, which its frame pointer points at. */
struct FrameRecord {
  /// The frame pointer of the function's caller, which points at the caller's record; `0` by default.
  std::uint64_t caller = 0;
  /// The address the function returns to; `0` by default.
  std::uint64_t return_address = 0;
};

/// The bytes of a frame record: `16`. A stack is aligned to them, and so is every record on it.
inline constexpr std::uintptr_t kFrameRecordBytes = sizeof(FrameRecord);
/// The bytes of an instruction: `4`. Every instruction is aligned to them, and so is every return address.
inline constexpr std::uintptr_t kInstructionBytes = 4;

/** @brief A run of addresses, from its lowest up to the one after its last. */
struct AddressRange {
  /// The lowest address in the range; `0` by default.
  std::uintptr_t lowest = 0;
  /// The address after the range's last; `0` by default, which leaves the range empty.
  std::uintptr_t end = 0;
};

/**
 * @brief Whether an address lies in a range.
 * @param range The range.
 * @param address The address; any value.
 * @return `true` if it is at least `range.lowest` and below `range.end`.
 */
constexpr bool Contains(AddressRange range, std::uintptr_t address) {
  return address >= range.lowest && address < range.end;
}

/** @brief What a walk may read, and what a return address it keeps has to be. */
struct WalkBounds {
  /// The memory a walk may read frame records in; empty by default, which lets a walk read nothing.
  AddressRange records;
  /// The kernel's code, which every return address a walk keeps lies in; empty by default, which lets a walk keep
  /// nothing. A sample keeps an address in 32 bits, so its `end` is at most 2^32.
  AddressRange code;
};

/**
 * @brief Whether a walk may read a frame record at an address.
 * @param record The address.
 * @param memory The memory the walk may read records in.
 * @return `true` if the address is a multiple of `kFrameRecordBytes` and the record's bytes lie within `memory`.
 */
constexpr bool IsFrameRecord(std::uintptr_t record, AddressRange memory) {
  return record % kFrameRecordBytes == 0 && Contains(memory, record) && memory.end - record >= kFrameRecordBytes;
}

/**
 * @brief Whether an address can be one a function returns to.
 * @param address The address; any value.
 * @param code The kernel's code.
 * @return `true` if it is a multiple of `kInstructionBytes` within `code`.
 */
constexpr bool IsReturnAddress(std::uint64_t address, AddressRange code) {
  return address % kInstructionBytes == 0 && Contains(code, static_cast<std::uintptr_t>(address));
}

/**
 * @brief Reads the return addresses along a chain of frame records.
 * @param record The innermost frame record's address, as the interrupted function's frame pointer gave it; any
 *        value.
 * @param bounds The memory the walk may read, every address of which has to be readable, and the kernel's code.
 * @param addresses Where the return addresses go, the innermost first; its size is the most the walk reads.
 * @return How many it wrote. The walk ends once `addresses` is full, at a record `IsFrameRecord()` refuses, and
 *         before a return address `IsReturnAddress()` refuses. A record whose caller's frame pointer is not above
 *         it is the last one read, so a chain that leads back into itself ends.
 */
inline std::size_t WalkFrames(std::uintptr_t record, WalkBounds bounds, std::span<std::uint32_t> addresses) {
  std::size_t found = 0;
  for (std::uint32_t &address : addresses) {
    if (!IsFrameRecord(record, bounds.records)) {
      break;
    }
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast,performance-no-int-to-ptr): a frame pointer is an address, and IsFrameRecord() found its record readable
    const FrameRecord &frame = *reinterpret_cast<const FrameRecord *>(record);
    if (!IsReturnAddress(frame.return_address, bounds.code)) {
      break;
    }
    address = static_cast<std::uint32_t>(frame.return_address);
    ++found;
    if (frame.caller <= record) {
      break;
    }
    record = static_cast<std::uintptr_t>(frame.caller);
  }
  return found;
}

}  // namespace prvsly::profiler

#endif  // PRVSLY_CORE_PROFILER_FRAME_WALK_HPP_
