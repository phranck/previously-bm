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
 * @brief Does nothing, and is no `constexpr` function, so `StreamLimits` with a limit above the table does not compile: its constructor calls this then.
 */
inline void StreamLimitAboveTheTable() {}

/** @brief How many streams a `StreamCount` lets in, fixed when the program is compiled. */
struct StreamLimits {
  /** @brief Activity Monitor's limits: `kStreamsPerSource` per source and `kStreamsInAll` in all. */
  consteval StreamLimits() = default;

  /**
   * @brief Limits an owner of streams gives its count.
   * @param most_per_source The most one source holds open, from `1` up.
   * @param most_in_all The most open at once from all sources, from `1` to `kStreamsInAll`, the size of every count's table; a larger one fails the compile.
   */
  consteval StreamLimits(std::size_t most_per_source, std::size_t most_in_all)  // NOLINT(bugprone-easily-swappable-parameters): a limit per source and one in all, named at every call
      : per_source(most_per_source), in_all(most_in_all) {
    if (in_all > kStreamsInAll) {
      StreamLimitAboveTheTable();
    }
  }

  std::size_t per_source = kStreamsPerSource;  ///< The most one source holds open; `kStreamsPerSource` by default.
  std::size_t in_all = kStreamsInAll;          ///< The most open at once from all sources, at most `kStreamsInAll`, the table's size; `kStreamsInAll` by default.
};

/** @brief The streams that are open. */
class StreamCount {
public:
  /**
   * @brief A count with no stream open.
   * @param limits How many streams it lets in; Activity Monitor's by default.
   */
  constexpr explicit StreamCount(StreamLimits limits = StreamLimits{}) : m_Limits(limits) {}

  /**
   * @brief Counts one more stream for a source, where that is allowed.
   * @param source Where the stream was asked for from.
   * @return `true` if it was counted, and then it must be given back with
   *         `GiveBack()`; `false` if the source holds `StreamLimits::per_source`
   *         already or `StreamLimits::in_all` are open.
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

  StreamLimits m_Limits{};                    ///< How many streams it lets in; the constructor sets it, Activity Monitor's before.
  std::array<Slot, kStreamsInAll> m_Slots{};  ///< One slot for each stream there can be; all unused at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_STREAM_COUNT_HPP_
