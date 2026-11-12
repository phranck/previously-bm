/**
 * @file stream_count.hpp
 * @brief How many event streams are open, and from which source.
 *
 * Every stream holds a task for as long as it is open, and a page opens one per
 * Activity Monitor, so a few browsers on one desk fit while a machine opening
 * streams in a loop does not. Each route with streams counts its own, with the
 * limits it gives its count. The table is as large as the most streams there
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

/// The most streams one source holds open unless its count says otherwise: `4`, Activity Monitor's.
inline constexpr std::size_t kStreamsPerSource = 4;

/// The most streams open at once, from all sources, unless the count says otherwise: `8`, Activity Monitor's, and the size of every count's table.
inline constexpr std::size_t kStreamsInAll = 8;

/**
 * @brief The limits an owner of streams gives its `StreamCount`, fixed when the program is compiled.
 * @tparam kMostPerSource The most streams one source holds open, from `1` up.
 * @tparam kMostInAll The most streams open at once from all sources, from `1` to `kStreamsInAll`, the size of every count's table; a larger one fails the compile.
 */
template <std::size_t kMostPerSource, std::size_t kMostInAll>
struct StreamLimits {
  static_assert(kMostInAll <= kStreamsInAll, "a stream count's table holds kStreamsInAll streams");
};

/** @brief The streams that are open. */
class StreamCount {
public:
  /**
   * @brief A count with no stream open.
   * @tparam kMostPerSource The most streams one source holds open; `kStreamsPerSource`, Activity Monitor's, by default.
   * @tparam kMostInAll The most streams open at once from all sources; `kStreamsInAll`, Activity Monitor's, by default.
   * @param limits The limits, which name both as `StreamLimits`; none for Activity Monitor's.
   */
  template <std::size_t kMostPerSource = kStreamsPerSource, std::size_t kMostInAll = kStreamsInAll>
  constexpr explicit StreamCount([[maybe_unused]] StreamLimits<kMostPerSource, kMostInAll> limits = {}) : m_nPerSource(kMostPerSource), m_nInAll(kMostInAll) {}

  /**
   * @brief Counts one more stream for a source, where that is allowed.
   * @param source Where the stream was asked for from.
   * @return `true` if it was counted, and then it must be given back with
   *         `GiveBack()`; `false` if the source holds its limit per source
   *         already or the limit in all are open.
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

  std::size_t m_nPerSource = kStreamsPerSource;  ///< The most streams one source holds open; the constructor sets it, `kStreamsPerSource` before.
  std::size_t m_nInAll = kStreamsInAll;          ///< The most streams open at once, at most `kStreamsInAll`; the constructor sets it, `kStreamsInAll` before.
  std::array<Slot, kStreamsInAll> m_Slots{};     ///< One slot for each stream there can be; all unused at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_STREAM_COUNT_HPP_
