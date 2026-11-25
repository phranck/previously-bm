/**
 * @file supply_voltage.hpp
 * @brief The voltage a Raspberry Pi 5 is supplied with: the firmware command that asks its PMIC, and the reading out of the firmware's answer.
 *
 * The Pi 5's PMIC measures the supply on its channel `EXT5V_V`, and the
 * firmware tells it to `vcgencmd pmic_read_adc EXT5V_V` as a line such as
 * `     EXT5V_V volt(24)=5.06520000V` (Raspberry Pi's documentation of
 * `pmic_read_adc`). A channel the firmware does not recognize gets every
 * channel listed instead, so the reading is looked for anywhere in the answer.
 * A board without that PMIC, such as the Pi 4, answers with an error and no
 * such line, and has no supply voltage. The board sends the command
 * (`boards/raspberry-pi/admin/pi_board_source.cpp`); reading the answer is
 * pure, so `supply_voltage_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_BOARD_SUPPLY_VOLTAGE_HPP_
#define PRVSLY_INTERFACE_ADMIN_BOARD_SUPPLY_VOLTAGE_HPP_

#include <optional>
#include <string_view>

namespace prvsly::admin {

/// The firmware command that asks the PMIC for the supply voltage: `"pmic_read_adc EXT5V_V"`, as `vcgencmd` sends it.
inline constexpr std::string_view kSupplyVoltageCommand = "pmic_read_adc EXT5V_V";

/**
 * @brief The supply voltage out of the firmware's answer to `kSupplyVoltageCommand`.
 * @param answer The firmware's text, without its terminating zero.
 * @return The volts of the first `EXT5V_V volt(<n>)=<digits>[.<digits>]V` in @p answer; none where there is no such reading, which is the answer of a board without the PMIC.
 */
[[nodiscard]] std::optional<double> SupplyVoltsFromAnswer(std::string_view answer);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_BOARD_SUPPLY_VOLTAGE_HPP_
