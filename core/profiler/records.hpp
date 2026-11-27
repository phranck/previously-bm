/**
 * @file records.hpp
 * @brief The records of a profile: a sample of where a core was, and a mark at the begin or the end of a step.
 *
 * A record is a run of 32-bit words. Its first word, the head, holds its length in words, what it is and, for a
 * mark, which step it marks and in which lane, so whoever reads a core's records steps from one to the next
 * without knowing every kind. Two steps of one kind that overlap, such as two requests on two connections, are
 * marked in two lanes, so each end finds its begin. A time is the count of the clock whose frequency the recording's header names (`recording.hpp`), in two
 * words, the low one first. A code address takes one word: the kernel's text, the m68k's addresses and the i860's
 * all lie below 4 GiB.
 *
 * A sample: the head, the time, the program counter the interrupt found, the link register beside it, the
 * emulated CPU's program counter or `0`, and then the return addresses read from the chain of frame records, the
 * innermost first, as many as were found. A mark: the head and the time.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PROFILER_RECORDS_HPP_
#define PRVSLY_CORE_PROFILER_RECORDS_HPP_

#include "core/memory/span_at.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::profiler {

/** @brief What a record is: the value in bits 8 to 15 of its head. */
enum class RecordKind : std::uint8_t {
  Sample = 1,       ///< Where a core was when its sampling interrupt came.
  MarkBegin = 2,    ///< A step begins on the core.
  MarkEnd = 3,      ///< The step that began ends.
  MarkInstant = 4,  ///< A single moment, with no step around it.
};

/// The bits of a head that hold the record's length in words: the low eight, so a record has at most `255` words.
inline constexpr std::uint32_t kLengthMask = 0xFF;
/// The bits of a head that hold the record's kind, once shifted down by `kKindShift`: eight.
inline constexpr std::uint32_t kKindMask = 0xFF;
/// How far the kind is shifted in a head: `8` bits, above the length.
inline constexpr unsigned kKindShift = 8;
/// How far a mark's identifier is shifted in a head: `16` bits, above the kind. A sample has `0` there.
inline constexpr unsigned kMarkShift = 16;
/// The bits of a head that hold a mark's identifier, once shifted down by `kMarkShift`: eight.
inline constexpr std::uint32_t kMarkMask = 0xFF;
/// How far a mark's lane is shifted in a head: `24` bits, above the identifier. A sample has `0` there.
inline constexpr unsigned kLaneShift = 24;
/// The bits in a word: `32`. A time's high word is the time shifted down by them.
inline constexpr unsigned kWordBits = 32;

/// The word of a record that holds its head: `0`, the first.
inline constexpr std::size_t kHeadWord = 0;
/// The word of a record that holds the low half of its time: `1`, after the head.
inline constexpr std::size_t kTicksLowWord = 1;
/// The word that holds the high half of its time: `2`.
inline constexpr std::size_t kTicksHighWord = 2;
/// The word of a sample that holds the kernel's program counter: `3`.
inline constexpr std::size_t kPcWord = 3;
/// The word of a sample that holds the link register: `4`.
inline constexpr std::size_t kLrWord = 4;
/// The word of a sample that holds the emulated CPU's program counter, or `0` where the core runs none: `5`.
inline constexpr std::size_t kGuestPcWord = 5;
/// The words every sample has before its return addresses: `6`, which is also the word the first of them is in.
inline constexpr std::size_t kSampleFixedWords = 6;
/// The most return addresses a sample holds: `16`. The walk along the frame records ends there at the latest.
inline constexpr std::size_t kFramesMax = 16;
/// The words of the longest sample: `22`.
inline constexpr std::size_t kSampleWordsMax = kSampleFixedWords + kFramesMax;
/// The words of a mark: `3`, the head and the time.
inline constexpr std::size_t kMarkWords = 3;

/// Room for the longest sample. The walk writes the return addresses in from `kSampleFixedWords` on, and
/// `SealSample()` fills in the words before them.
using SampleWords = std::array<std::uint32_t, kSampleWordsMax>;
/// A mark's words.
using MarkWords = std::array<std::uint32_t, kMarkWords>;

/**
 * @brief A record's head.
 * @param kind What the record is.
 * @param words Its length in words, the head included, `1` to `255`.
 * @param mark For a mark, which step it marks; `0` for a sample.
 * @param lane For a mark, the lane its step runs in, `0` where steps of its kind never overlap; `0` for a sample.
 * @return The head: the length in bits 0 to 7, the kind in bits 8 to 15, the mark in bits 16 to 23 and the lane
 *         in bits 24 to 31.
 */
constexpr std::uint32_t RecordHead(RecordKind kind, std::size_t words, std::uint8_t mark, std::uint8_t lane) {
  return (static_cast<std::uint32_t>(words) & kLengthMask) | (static_cast<std::uint32_t>(kind) << kKindShift) |
         (static_cast<std::uint32_t>(mark) << kMarkShift) | (static_cast<std::uint32_t>(lane) << kLaneShift);
}

/**
 * @brief A record's length.
 * @param head The record's head.
 * @return Its length in words, the head included.
 */
constexpr std::size_t RecordWords(std::uint32_t head) { return head & kLengthMask; }

/**
 * @brief What a record is.
 * @param head The record's head.
 * @return Its kind, as `RecordHead()` put it there.
 */
constexpr RecordKind KindOf(std::uint32_t head) { return static_cast<RecordKind>((head >> kKindShift) & kKindMask); }

/**
 * @brief The step a mark marks.
 * @param head The mark's head.
 * @return The mark's identifier; `0` for a sample.
 */
constexpr std::uint8_t MarkOf(std::uint32_t head) { return static_cast<std::uint8_t>((head >> kMarkShift) & kMarkMask); }

/**
 * @brief The lane a mark's step runs in.
 * @param head The mark's head.
 * @return The lane; `0` for a sample.
 */
constexpr std::uint8_t LaneOf(std::uint32_t head) { return static_cast<std::uint8_t>(head >> kLaneShift); }

/**
 * @brief The time of a record.
 * @param record The record's words. One with fewer than `kTicksHighWord + 1` stops the program, as `At()` does.
 * @return The clock's count the record was written at.
 */
constexpr std::uint64_t TicksOf(std::span<const std::uint32_t> record) {
  return At(record, kTicksLowWord) | (std::uint64_t{At(record, kTicksHighWord)} << kWordBits);
}

/** @brief What a sample holds before its return addresses, apart from its head. */
struct SampleFields {
  /// The clock's count at the interrupt; `0` by default.
  std::uint64_t ticks = 0;
  /// The kernel's program counter the interrupt found; `0` by default.
  std::uint32_t pc = 0;
  /// The link register beside it, which names the caller where the interrupted function keeps no frame record;
  /// `0` by default.
  std::uint32_t lr = 0;
  /// The emulated CPU's program counter; `0`, the default, where the core runs none.
  std::uint32_t guest_pc = 0;
};

/**
 * @brief Completes a sample whose return addresses are in place.
 * @param words The sample's room, with the return addresses in the words from `kSampleFixedWords` on; the words
 *        before them are written here.
 * @param frames How many return addresses there are; more than `kFramesMax` counts as `kFramesMax`.
 * @param fields What the words before the return addresses hold.
 * @return The sample: the first `kSampleFixedWords` words and the return addresses.
 */
constexpr std::span<const std::uint32_t> SealSample(SampleWords &words, std::size_t frames, const SampleFields &fields) {
  const std::size_t length = kSampleFixedWords + std::min(frames, kFramesMax);
  std::get<kHeadWord>(words) = RecordHead(RecordKind::Sample, length, 0, 0);
  std::get<kTicksLowWord>(words) = static_cast<std::uint32_t>(fields.ticks);
  std::get<kTicksHighWord>(words) = static_cast<std::uint32_t>(fields.ticks >> kWordBits);
  std::get<kPcWord>(words) = fields.pc;
  std::get<kLrWord>(words) = fields.lr;
  std::get<kGuestPcWord>(words) = fields.guest_pc;
  return std::span<const std::uint32_t>(words).first(length);
}

/**
 * @brief A mark.
 * @param kind `MarkBegin`, `MarkEnd` or `MarkInstant`.
 * @param mark Which step it marks, an index into the names the recording's header lists.
 * @param lane The lane the step runs in, `0` where steps of its kind never overlap.
 * @param ticks The clock's count at the mark.
 * @return The mark's words.
 */
constexpr MarkWords MarkRecord(RecordKind kind, std::uint8_t mark, std::uint8_t lane, std::uint64_t ticks) {
  return {RecordHead(kind, kMarkWords, mark, lane), static_cast<std::uint32_t>(ticks),
          static_cast<std::uint32_t>(ticks >> kWordBits)};
}

}  // namespace prvsly::profiler

#endif  // PRVSLY_CORE_PROFILER_RECORDS_HPP_
