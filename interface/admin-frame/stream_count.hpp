/**
 * @file stream_count.hpp
 * @brief How many event streams are open, and from which source.
 *
 * Every stream holds a task for as long as it is open, and a page opens one per
 * Activity Monitor, so a few browsers on one desk fit while a machine opening
 * streams in a loop does not. The table is as large as the most streams there
 * can be. Pure, so `stream_count_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_STREAM_COUNT_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_STREAM_COUNT_HPP_

#include "interface/admin-access/source_address.hpp"

#include <array>
#include <cstddef>

namespace prvsly::admin {

/// The most streams one source holds open: `4`.
inline constexpr std::size_t kStreamsPerSource = 4;

/// The most streams open at once, from all sources: `8`.
inline constexpr std::size_t kStreamsInAll = 8;

/** @brief The streams that are open. */
class StreamCount {
public:
  /**
   * @brief Counts one more stream for a source, where that is allowed.
   * @param source Where the stream was asked for from.
   * @return `true` if it was counted, and then it must be given back with
   *         `GiveBack()`; `false` if the source holds `kStreamsPerSource`
   *         already or `kStreamsInAll` are open.
   */
  [[nodiscard]] bool Take(SourceAddress source);

  /**
   * @brief Counts one stream of a source as closed.
   * @param source The source it was counted for; a source without a stream changes nothing.
   */
  void GiveBack(SourceAddress source);

private:
  /** @brief One open stream. */
  struct Slot {
    bool used = false;         ///< Whether a stream is here; `false` by default.
    SourceAddress source = 0;  ///< Whom it belongs to; `0` by default.
  };

  std::array<Slot, kStreamsInAll> m_Slots{};  ///< One slot for each stream there can be; all unused at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_STREAM_COUNT_HPP_
