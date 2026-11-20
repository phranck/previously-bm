/**
 * @file utcp_switch_test.cpp
 * @brief Tests the UTCP switch: where it stands, what it does, and that every
 *        build offers it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/f12/menu_input.hpp"

namespace {

/**
 * @brief Checks the UTCP switch's structure, its place and its availability.
 * @return `true` when the switch stands in the Administration panel and not in
 *         the Network panel, has the approved behavior and is enabled, as it
 *         is in every build unless the user switches it off.
 */
bool UtcpSwitchMatches() {
  using namespace prvsly::f12;
  const Control *control = ControlOf(PanelId::Administration, Setting::Utcp);
  const MenuValues values;
  return control != nullptr && ControlOf(PanelId::Network, Setting::Utcp) == nullptr && control->kind == Kind::Switch &&
         control->label == "UTCP" && control->effect == Effect::AtOnce && control->enabled == Enabled::Always &&
         IsEnabled(*control, values);
}

}  // namespace

/**
 * @brief Runs the UTCP switch test.
 * @return The check framework's result.
 */
int main() {
  prvsly::test::Check(UtcpSwitchMatches(), "UTCP switch", "the switch is enabled in every build");
  return prvsly::test::Finish();
}
