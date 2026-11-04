/**
 * @file activity_readings.hpp
 * @brief What Activity Monitor draws: the board, its memory, its load, what the emulator costs, and what each core does.
 *
 * `GET /api/activity` gives all of it in one object, and the stream gives it
 * in two kinds of event: `rest`, the object without the cores, and `cores`,
 * only the cores, because the cores change faster. The members are those of the
 * Python service's, so the page reads them unchanged. A figure that cannot be
 * had is `null` and the page draws it as a gap, not as zero. Pure, so
 * `activity_readings_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_BOARD_ACTIVITY_READINGS_HPP_
#define PRVSLY_INTERFACE_ADMIN_BOARD_ACTIVITY_READINGS_HPP_

#include "host/system.h"
#include "interface/admin-board/activity_sampler.hpp"
#include "interface/admin-board/board_source.hpp"
#include "interface/admin-board/load_average.hpp"
#include "interface/admin-frame/platform.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <optional>
#include <string_view>

namespace prvsly::admin {

/// The places after the point of a share in per cent: `1`.
inline constexpr unsigned kSharePlaces = 1;

/// The places after the point of a load figure: `2`, as every tool that shows one has shown it.
inline constexpr unsigned kLoadPlaces = 2;

/// Everything Activity Monitor draws but the cores.
struct ActivityRest {
  std::string_view model;                        ///< The machine's description; empty where it does not say, which is `null`. Empty by default.
  prvsly_board board = PRVSLY_BOARD_OTHER;       ///< Which board; `PRVSLY_BOARD_OTHER` by default, which is `null`.
  std::optional<LoadReading> load;               ///< The load, or none where no cores have been read; none by default.
  std::optional<MemoryReading> memory;           ///< The memory, or none; none by default.
  std::optional<EmulatorCost> emulator;          ///< What the emulator costs, or none while it does not run; none by default.
};

/**
 * @brief Takes what is not the cores.
 * @param platform The machine, for its description.
 * @param board The board, for the rest.
 * @param load The load, which is kept up to date elsewhere (`LoadAverage::Update()`).
 * @param sampler The asker's sampler, for the emulator's cost since it last asked.
 * @param now The time in seconds on a clock that only goes forward.
 * @return The readings.
 */
[[nodiscard]] ActivityRest ReadRest(const Platform &platform, const BoardSource &board, const LoadAverage &load, ActivitySampler &sampler, double now);

/**
 * @brief Writes the members of `rest`, inside an object that is open: `model`, `board`, `load`, `memory` and `emulator`.
 * @param body The writer.
 * @param rest What was read.
 */
void WriteRestMembers(json::Writer &body, const ActivityRest &rest);

/**
 * @brief Writes the member `cores`, inside an object that is open: a list of the shares in per cent, or `null`.
 * @param body The writer.
 * @param cores The shares, or none, which is written as `null`.
 */
void WriteCoresMember(json::Writer &body, const std::optional<CoreShares> &cores);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_BOARD_ACTIVITY_READINGS_HPP_
