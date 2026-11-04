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

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_BOARD_BOARD_NAME_HPP_
