/**
 * @file board_name.hpp
 * @brief The name the page draws a board by.
 *
 * The page shows the board's picture under its model and keys the picture by
 * this name: `board-pi5.svg` for `pi5`. A board without a name is drawn as the
 * page's default. Pure, so `board_name_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_BOARD_BOARD_NAME_HPP_
#define PRVSLY_INTERFACE_ADMIN_BOARD_BOARD_NAME_HPP_

#include "host/system.h"

#include <string_view>

namespace prvsly::admin {

/// The name of a Raspberry Pi 4 Model B: `pi4`.
inline constexpr std::string_view kNamePi4 = "pi4";

/// The name of a Raspberry Pi 5 Model B: `pi5`.
inline constexpr std::string_view kNamePi5 = "pi5";

/// The name of a Compute Module 4: `cm4`.
inline constexpr std::string_view kNameCm4 = "cm4";

/// The name of a Compute Module 5: `cm5`.
inline constexpr std::string_view kNameCm5 = "cm5";

/**
 * @brief The name of a board.
 * @param board Any of `prvsly_board`.
 * @return `kNamePi4`, `kNamePi5`, `kNameCm4` or `kNameCm5`; an empty text for `PRVSLY_BOARD_OTHER` and for any value that is no board, which the answers write as `null`.
 */
[[nodiscard]] std::string_view BoardName(prvsly_board board);

/// Circle's name of a Compute Module 4: `"Compute Module 4"`.
inline constexpr std::string_view kCircleNameCm4 = "Compute Module 4";

/// Circle's name of a Compute Module 4S: `"Compute Module 4S"`.
inline constexpr std::string_view kCircleNameCm4s = "Compute Module 4S";

/// Circle's name of a Compute Module 5: `"Compute Module 5"`.
inline constexpr std::string_view kCircleNameCm5 = "Compute Module 5";

/// Circle's name of a Compute Module 5 Lite: `"Compute Module 5 Lite"`.
inline constexpr std::string_view kCircleNameCm5Lite = "Compute Module 5 Lite";

/// What a person reads for a Compute Module 4: `"Raspberry Pi CM4"`.
inline constexpr const char *kShownNameCm4 = "Raspberry Pi CM4";

/// What a person reads for a Compute Module 4S: `"Raspberry Pi CM4S"`.
inline constexpr const char *kShownNameCm4s = "Raspberry Pi CM4S";

/// What a person reads for a Compute Module 5: `"Raspberry Pi CM5"`.
inline constexpr const char *kShownNameCm5 = "Raspberry Pi CM5";

/// What a person reads for a Compute Module 5 Lite: `"Raspberry Pi CM5 Lite"`.
inline constexpr const char *kShownNameCm5Lite = "Raspberry Pi CM5 Lite";

/**
 * @brief The board's name as the F12 menu and the web UI show it.
 *
 * Circle names the Compute Modules "Compute Module 4" and so on
 * (`s_MachineName` in Circle's `lib/machineinfo.cpp`), while it names the
 * other boards "Raspberry Pi 4 Model B" and "Raspberry Pi 5". The Compute
 * Modules get names of the same form here, so every board reads as a
 * Raspberry Pi.
 *
 * @param circle_name The name Circle gives the board
 *        (`CMachineInfo::GetMachineName()`), not `nullptr`.
 * @return `kShownNameCm4`, `kShownNameCm4s`, `kShownNameCm5` or
 *         `kShownNameCm5Lite` for Circle's `kCircleNameCm4`,
 *         `kCircleNameCm4s`, `kCircleNameCm5` or `kCircleNameCm5Lite`;
 *         @p circle_name itself for any other name. Valid as long as
 *         @p circle_name is.
 */
[[nodiscard]] const char *ShownBoardName(const char *circle_name);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_BOARD_BOARD_NAME_HPP_
