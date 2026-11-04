/**
 * @file busy_share.hpp
 * @brief How much of the time between two readings a core was busy.
 *
 * A core's times only grow, so one reading says nothing about now: what the
 * board is doing is the difference between two. The load average and Activity
 * Monitor's bars both are made of this. Pure, so `activity_sampler_test.cpp`
 * tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_BOARD_BUSY_SHARE_HPP_
#define PRVSLY_INTERFACE_ADMIN_BOARD_BUSY_SHARE_HPP_

#include "interface/admin-board/board_source.hpp"

#include <algorithm>

namespace prvsly::admin {

/// The smallest share of time a core can be busy for: `0.0`, none of it.
inline constexpr double kBusyShareLeast = 0.0;

/// The largest share of time a core can be busy for: `1.0`, all of it.
inline constexpr double kBusyShareMost = 1.0;

/**
 * @brief The share of the time between two readings that a core was busy.
 * @param before The core's times at the earlier reading.
 * @param after The core's times at the later one.
 * @return From `kBusyShareLeast` to `kBusyShareMost`. Two readings at the same moment, or a core whose time went back, give `kBusyShareLeast`: nothing has happened. A share beyond the range, which two clocks read a moment apart can give, is held to it.
 */
[[nodiscard]] inline double BusyShare(const CoreTime &before, const CoreTime &after) {
  const double spent = after.total_seconds - before.total_seconds;
  if (spent <= 0.0) {
    return kBusyShareLeast;
  }
  return std::clamp((after.busy_seconds - before.busy_seconds) / spent, kBusyShareLeast, kBusyShareMost);
}

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_BOARD_BUSY_SHARE_HPP_
