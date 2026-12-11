/**
 * @file shown_board_name.hpp
 * @brief The Pi's name as a person reads it, from the name Circle gives it.
 *
 * `prvsly_board_name()` (`host_entry.cpp`) hands the layers above this name,
 * so they never see Circle's own names. Pure, so `shown_board_name_test.cpp`
 * tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_SHOWN_BOARD_NAME_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_SHOWN_BOARD_NAME_HPP_

#include <string_view>

namespace prvsly {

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
 * @brief The board's name as the Control Board and the web UI show it.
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

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_SHOWN_BOARD_NAME_HPP_
