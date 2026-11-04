/**
 * @file shared_members.hpp
 * @brief The members of an answer that `/api/pi` and `/api/activity` both give: the model, the board and the memory.
 *
 * Each writes one member of the object that is open, as the page reads it. A
 * reading that is missing is `null`, which the page draws as a gap. Pure, so
 * `shared_members_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_BOARD_SHARED_MEMBERS_HPP_
#define PRVSLY_INTERFACE_ADMIN_BOARD_SHARED_MEMBERS_HPP_

#include "host/system.h"
#include "interface/admin-board/board_source.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <optional>
#include <string_view>

namespace prvsly::admin {

/// The member that gives what the emulator costs.
inline constexpr std::string_view kKeyEmulator = "emulator";

/// The member that gives the seconds since the board, or the emulator, started.
inline constexpr std::string_view kKeyUptimeSeconds = "uptime_seconds";

/// The member that gives the share of one core the emulator uses, in per cent.
inline constexpr std::string_view kKeyCpuPercent = "cpu_percent";

/// The member that gives the megabytes the emulator holds.
inline constexpr std::string_view kKeyMemoryMb = "memory_mb";

/// The member that gives how large the memory or the card is, in megabytes.
inline constexpr std::string_view kKeyTotalMb = "total_mb";

/**
 * @brief Writes the member `model`: what a person reads under the board's picture.
 * @param body The writer, inside an object.
 * @param model The machine's description, such as `Raspberry Pi 5 Model B Rev 1.0`; empty for a machine that does not say, which is written as `null`.
 */
void WriteModel(json::Writer &body, std::string_view model);

/**
 * @brief Writes the member `board`: the name the page draws the board's picture by.
 * @param body The writer, inside an object.
 * @param board Any of `prvsly_board`; one without a name (`BoardName()`) is written as `null`.
 */
void WriteBoard(json::Writer &body, prvsly_board board);

/**
 * @brief Writes the member `memory`: the total and what is available, in megabytes.
 * @param body The writer, inside an object.
 * @param memory The reading, or none, which is written as `null`.
 */
void WriteMemory(json::Writer &body, const std::optional<MemoryReading> &memory);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_BOARD_SHARED_MEMBERS_HPP_
