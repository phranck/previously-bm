/**
 * @file utcp_switch_test.hpp
 * @brief The shared check for the UTCP switch in test and release builds.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_UTCP_SWITCH_TEST_HPP_
#define PRVSLY_INTERFACE_F12_UTCP_SWITCH_TEST_HPP_

#include "interface/f12/menu_input.hpp"

namespace prvsly::f12 {

/**
 * @brief Checks the UTCP switch's structure, its place and its availability in the current build.
 * @return `true` when the switch stands in the Administration panel and not in
 *         the Network panel, has the approved behavior and is enabled in
 *         every build, unless the user switches it off.
 */
inline bool UtcpSwitchMatchesBuild() {
  const Control *control = ControlOf(PanelId::Administration, Setting::Utcp);
  MenuValues values;
  return control != nullptr && ControlOf(PanelId::Network, Setting::Utcp) == nullptr && control->kind == Kind::Switch &&
         control->label == "UTCP" && control->effect == Effect::AtOnce && control->enabled == Enabled::Always &&
         IsEnabled(*control, values);
}

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_UTCP_SWITCH_TEST_HPP_
