/**
 * @file supply_voltage_test.cpp
 * @brief Tests reading the supply voltage out of the firmware's answer (`supply_voltage.hpp`): a Pi 5's line, every channel listed, a Pi 4's error, and text that only looks like a reading.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-board/supply_voltage.hpp"

#include <cmath>
#include <optional>
#include <string_view>

namespace {

using prvsly::admin::SupplyVoltsFromAnswer;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "supply voltage";

/// How far a reading may lie from the value it is compared with: `1e-9` volts, far below the firmware's eight places.
constexpr double kTolerance = 1e-9;

/// What the Pi 5 the Raspberry Pi documentation shows answers `pmic_read_adc EXT5V_V` with.
constexpr std::string_view kPi5Answer = "     EXT5V_V volt(24)=5.06520000V";

/// The end of the list a Pi 5 answers with where the channel is not recognized: the two lines before the supply and the supply.
constexpr std::string_view kEveryChannel = "   0V8_AON_V volt(19)=0.80146450V\n      HDMI_V volt(23)=5.06654000V\n     EXT5V_V volt(24)=5.06788000V\n";

/// What a Pi 4 answers: it has no PMIC to ask, so the firmware does not know the command.
constexpr std::string_view kPi4Answer = R"(error=1 error_msg="Command not registered")";

/**
 * @brief Whether a reading is there and is a value.
 * @param reading The reading.
 * @param volts The value expected.
 * @return `true` if @p reading holds @p volts within `kTolerance`.
 */
bool Reads(const std::optional<double> &reading, double volts) { return reading && std::fabs(*reading - volts) < kTolerance; }

void TestAPi5SaysItsSupplyVoltage() {
  Check(Reads(SupplyVoltsFromAnswer(kPi5Answer), 5.0652), kName, "a Pi 5's line is its supply voltage, the spaces in front left aside");
}

void TestTheSupplyIsFoundInEveryChannelListed() {
  Check(Reads(SupplyVoltsFromAnswer(kEveryChannel), 5.06788), kName, "where every channel is listed, the supply is EXT5V_V and not the HDMI rail before it");
}

void TestAPi4HasNoSupplyVoltage() {
  Check(!SupplyVoltsFromAnswer(kPi4Answer), kName, "a Pi 4's error has no supply voltage");
  Check(!SupplyVoltsFromAnswer(""), kName, "nor has an empty answer");
}

void TestOnlyAWholeReadingIsAReading() {
  Check(Reads(SupplyVoltsFromAnswer("EXT5V_V volt(24)=5V"), 5.0), kName, "whole volts are a reading");
  Check(!SupplyVoltsFromAnswer("EXT5V_V volt(24)=5.06"), kName, "a number without its unit is not, since the answer was cut short");
  Check(!SupplyVoltsFromAnswer("EXT5V_V volt(24)=V"), kName, "a unit without a number is not");
  Check(!SupplyVoltsFromAnswer("EXT5V_V volt(24)"), kName, "a channel without its value is not");
  Check(!SupplyVoltsFromAnswer("EXT5V_V volt(x)=5.06V"), kName, "a channel whose number is not one is not");
  Check(!SupplyVoltsFromAnswer("EXT5V_A current(24)=0.5A"), kName, "a current is not a voltage");
}

}  // namespace

int main() {
  TestAPi5SaysItsSupplyVoltage();
  TestTheSupplyIsFoundInEveryChannelListed();
  TestAPi4HasNoSupplyVoltage();
  TestOnlyAWholeReadingIsAReading();
  return prvsly::test::Finish();
}
