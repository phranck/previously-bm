/**
 * @file recording_bytes.hpp
 * @brief A stopped recording as the bytes a download hands over: its header, then each core's records.
 *
 * The records stay where their cores wrote them. This holds the header's bytes and, for each core, where the
 * two runs of its ring lie (`Ring::Held()`), and reads any piece of the whole from there, so a recording of many
 * megabytes goes out without a second copy. The rings must stay as they are for as long as this is read, which
 * they do until the next recording starts.
 *
 * It has the two calls a body of an answer has, `Size()` and `Read()`, and knows nothing of the admin, so
 * `recording_bytes_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PROFILER_RECORDING_BYTES_HPP_
#define PRVSLY_CORE_PROFILER_RECORDING_BYTES_HPP_

#include "core/profiler/recording.hpp"
#include "core/profiler/ring.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::profiler {

/// The most cores a recording names: `4`, as a Pi 4 and a Pi 5 have.
inline constexpr std::size_t kCoresMax = 4;
/// The most marks a recording names: `16`.
inline constexpr std::size_t kMarksMax = 16;
/// The bytes of the longest header: `704`, one that names `kCoresMax` cores and `kMarksMax` marks.
inline constexpr std::size_t kHeaderBytesMax = HeaderBytes(kCoresMax, kMarksMax);

/// One core's records as its ring hands them out: the run up to the room's end, then the one from its start.
using HeldRuns = std::array<std::span<const std::uint32_t>, kHeldRuns>;

/** @brief A stopped recording, read piece by piece from where it lies. */
class RecordingBytes {
public:
  /** @brief No recording: `Size()` is `0` until `Assign()` takes one. */
  RecordingBytes() = default;

  /**
   * @brief Takes a stopped recording in place of the one it held.
   * @param header What the header holds. Its cores are those of @p cores, in the same order.
   * @param cores Each core's records, core 0's first, which stay as they are while this is read.
   * @return `true` once the recording is taken. `false`, and this holds none, for more cores than `kCoresMax`,
   *         more marks than `kMarksMax`, another number of cores in @p header than in @p cores, and a core whose
   *         runs are not as many words as its `CoreFigures::words_held` says.
   */
  [[nodiscard]] bool Assign(const Header &header, std::span<const HeldRuns> cores);

  /**
   * @brief How long the recording is.
   * @return The bytes of its header and of every core's records; `0` while it holds none.
   */
  [[nodiscard]] std::size_t Size() const { return m_nSize; }

  /**
   * @brief Reads a piece of the recording.
   * @param offset Where the piece starts, from `0` to `Size()`.
   * @param out Where the piece goes.
   * @return The bytes written: as many as @p out holds, or as are left after @p offset where that is fewer; `0`
   *         for an offset at or after the end.
   */
  [[nodiscard]] std::size_t Read(std::size_t offset, std::span<char> out) const;

private:
  std::array<std::byte, kHeaderBytesMax> m_Header{};                           ///< The header's bytes; all `0` at first.
  std::size_t m_nHeader = 0;                                                   ///< How many of them the header takes; `0` while it holds none.
  std::array<std::span<const std::uint32_t>, kCoresMax * kHeldRuns> m_Runs{};  ///< The cores' runs, one core's after the other's; all empty at first.
  std::size_t m_nRuns = 0;                                                     ///< How many of them belong to the recording; `0` while it holds none.
  std::size_t m_nSize = 0;                                                     ///< What `Size()` answers; `0` while it holds none.
};

}  // namespace prvsly::profiler

#endif  // PRVSLY_CORE_PROFILER_RECORDING_BYTES_HPP_
