/**
 * @file arm_boost_host.cpp
 * @brief The Pi's answer to `host/system.h`'s boost calls: `config.txt`'s
 *        boost line on the card, read and turned by `admin::ArmBoostSwitch`
 *        for a board that can boost (`admin::BoardCanBoost()`).
 *
 * The Control Board calls both on core 1; `card::` waits while core 0 is in FatFs.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "host/system.h"

#include "boards/raspberry-pi/admin/card_config_files.hpp"
#include "boards/raspberry-pi/admin/log_source.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "interface/admin-kernel/arm_boost.hpp"

#include <circle/machineinfo.h>

#include <optional>
#include <string_view>

namespace {

/**
 * @brief The card's boost switch, made at its first use.
 * @return The one switch over the card's files; it holds a read buffer of `admin::kConfigBytesMax`, so it is not on the stack.
 */
prvsly::admin::ArmBoostSwitch &BoostSwitch() {
  static prvsly::CardConfigFiles files;               // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the card, for the switch below
  static prvsly::admin::ArmBoostSwitch boost(files);  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): its buffer is too large for core 1's stack
  return boost;
}

/**
 * @brief Whether this board boosts with `arm_boost=1`.
 * @return `admin::BoardCanBoost()` for the revision code the firmware gives.
 */
bool ThisBoardCanBoost() { return prvsly::admin::BoardCanBoost(CMachineInfo::Get()->GetRevisionRaw()); }

}  // namespace

extern "C" enum prvsly_arm_boost_state prvsly_arm_boost(void) {
  if (!ThisBoardCanBoost()) {
    return PRVSLY_ARM_BOOST_NONE;
  }
  const std::optional<bool> state = BoostSwitch().State();
  if (!state) {
    return PRVSLY_ARM_BOOST_NONE;
  }
  return *state ? PRVSLY_ARM_BOOST_ON : PRVSLY_ARM_BOOST_OFF;
}

extern "C" int prvsly_arm_boost_set(int on) {
  if (!ThisBoardCanBoost()) {
    return 0;
  }
  const bool wanted = on != 0;
  const std::string_view line = wanted ? prvsly::admin::kArmBoostLineOn : prvsly::admin::kArmBoostLineOff;
  if (!BoostSwitch().Turn(wanted)) {
    prvsly::LogLine(prvsly::kAdminLogSource, LogError) << "config.txt's boost line could not be turned to " << line;
    return 0;
  }
  prvsly::LogLine(prvsly::kAdminLogSource, LogNotice) << "config.txt says " << line << " from the next start";
  return 1;
}
