/**
 * @file ring.hpp
 * @brief The ring of words one core writes its profile's records into.
 *
 * A core's sampling interrupt and its marks write records here, each a run of words whose first one states the
 * record's length (`records.hpp`). The ring has a fixed size. Once it is full, a new record takes the place of
 * the oldest ones, so a ring always holds the most recent records, and it counts the ones it gave up.
 *
 * One core writes a ring, and nothing reads it while that core may still write: whoever reads has stopped the
 * writer first. So the ring takes no lock and no atomic step, and a write costs the copy of its words. A ring is
 * aligned to a cache line and fills it, so the rings of two cores share none.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PROFILER_RING_HPP_
#define PRVSLY_CORE_PROFILER_RING_HPP_

#include "core/memory/span_at.hpp"
#include "core/profiler/records.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace prvsly::profiler {

/// The bytes of a cache line on the Pi 4's Cortex-A72 and the Pi 5's Cortex-A76: `64`. What one core writes while
/// a recording runs lies at least this far from what another writes.
inline constexpr std::size_t kCacheLineBytes = 64;
/// The runs of words `Ring::Held()` gives: `2`, the one up to the room's end and the one from its start.
inline constexpr std::size_t kHeldRuns = 2;

/** @brief One core's records, the most recent ones in a room of fixed size. */
class alignas(kCacheLineBytes) Ring {
public:
  /** @brief A ring without room, which refuses every write. */
  Ring() = default;

  /**
   * @brief A ring over the caller's words.
   * @param words The room, which outlives the ring. The ring uses the largest power of two of its words, so a
   *        position wraps with a mask, and none if the room is empty.
   */
  explicit Ring(std::span<std::uint32_t> words) : m_Words(words.first(std::bit_floor(words.size()))) {}

  /**
   * @brief Writes a record, in place of the oldest ones if the room is full; the writing core alone.
   * @param record The record's words. Its head states its length (`RecordHead()`), which is how the ring finds
   *        where the next record begins when it gives the oldest up.
   * @return `true` once the record is in; `false` for a record that is empty, larger than the room, or whose head
   *         states another length, and the ring is then as it was.
   */
  bool Write(std::span<const std::uint32_t> record) {
    const std::size_t length = record.size();
    if (length == 0 || length > m_Words.size() || RecordWords(record.front()) != length) {
      return false;
    }
    while (m_Written - m_Oldest + length > m_Words.size()) {
      m_Oldest += RecordWords(At(m_Words, Place(m_Oldest)));
      ++m_Overwritten;
    }
    // Two runs, the one up to the room's end and the one from its start, so no word's place is masked for itself.
    const std::size_t place = Place(m_Written);
    const std::size_t to_end = std::min(length, m_Words.size() - place);
    std::ranges::copy(record.first(to_end), m_Words.subspan(place).begin());
    std::ranges::copy(record.subspan(to_end), m_Words.begin());
    m_Written += length;
    return true;
  }

  /** @brief Forgets every record and every count, for a new recording; only while the writer is stopped. */
  void Clear() {
    m_Written = 0;
    m_Oldest = 0;
    m_Overwritten = 0;
  }

  /**
   * @brief How much was written.
   * @return The words of every record written since the ring was made or cleared, those given up included.
   */
  [[nodiscard]] std::uint64_t WordsWritten() const { return m_Written; }

  /**
   * @brief How many records gave way to newer ones.
   * @return The count since the ring was made or cleared; `0` while the room was never full.
   */
  [[nodiscard]] std::uint64_t RecordsOverwritten() const { return m_Overwritten; }

  /**
   * @brief How much the ring holds.
   * @return The words of the records it holds, at most the room's.
   */
  [[nodiscard]] std::size_t WordsHeld() const { return static_cast<std::size_t>(m_Written - m_Oldest); }

  /**
   * @brief The time of the oldest record the ring holds; only while the writer is stopped.
   *
   * Every record the profiler writes has its time in the two words after its head (`records.hpp`).
   *
   * @return The clock's count the record was written at, read where its two words lie, also across the room's
   *         end; none while the ring holds no record.
   */
  [[nodiscard]] std::optional<std::uint64_t> OldestTicks() const {
    if (WordsHeld() == 0) {
      return std::nullopt;
    }
    return At(m_Words, Place(m_Oldest + kTicksLowWord)) |
           (std::uint64_t{At(m_Words, Place(m_Oldest + kTicksHighWord))} << kWordBits);
  }

  /**
   * @brief The records the ring holds, the oldest first; only while the writer is stopped.
   * @return Two runs of words: the one up to the room's end, then the one from its start. Read one after the
   *         other they are whole records in the order they were written. The second is empty while the records
   *         do not wrap, and both are while the ring holds none.
   */
  [[nodiscard]] std::array<std::span<const std::uint32_t>, kHeldRuns> Held() const {
    const std::size_t held = WordsHeld();
    if (held == 0) {
      return {};
    }
    const std::size_t first = Place(m_Oldest);
    const std::size_t to_end = std::min(held, m_Words.size() - first);
    return {m_Words.subspan(first, to_end), m_Words.first(held - to_end)};
  }

private:
  /**
   * @brief Where a position lies in the room.
   * @param position A count of words written, any; the room is not empty.
   * @return Its index in the room.
   */
  [[nodiscard]] std::size_t Place(std::uint64_t position) const {
    return static_cast<std::size_t>(position) & (m_Words.size() - 1);
  }

  std::span<std::uint32_t> m_Words;  ///< The room, a power of two of words, or none.
  std::uint64_t m_Written = 0;       ///< The words written so far; where the next record goes, before the mask.
  std::uint64_t m_Oldest = 0;        ///< Where the oldest record held begins, counted as `m_Written` is.
  std::uint64_t m_Overwritten = 0;   ///< The records given up so far.
};

}  // namespace prvsly::profiler

#endif  // PRVSLY_CORE_PROFILER_RING_HPP_
