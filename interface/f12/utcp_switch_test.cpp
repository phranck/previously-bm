/**
 * @file utcp_switch_test.cpp
 * @brief Tests the UTCP switch in test and release builds.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/f12/menu_input.hpp"

namespace {

/** @brief The Network panel offers UTCP only for a test build. */
void TestUtcpSwitchFollowsTheBuild() {
  const prvsly::f12::Control *control = prvsly::f12::ControlOf(prvsly::f12::PanelId::Network, prvsly::f12::Setting::Utcp);
  prvsly::f12::MenuValues values;
  prvsly::test::Check(control != nullptr && control->kind == prvsly::f12::Kind::Switch && control->label == "UTCP" &&
                          control->effect == prvsly::f12::Effect::AtOnce && control->enabled == prvsly::f12::Enabled::TestBuild,
                      "UTCP switch", "the switch names its build restriction");
#if PRVSLY_TEST_API
  constexpr bool kExpected = true;
#else
  constexpr bool kExpected = false;
#endif
  prvsly::test::Check(control != nullptr && prvsly::f12::IsEnabled(*control, values) == kExpected, "UTCP switch",
                      "the switch is enabled exactly in a test build");
}

}  // namespace

/**
 * @brief Runs the build-specific UTCP switch test.
 * @return The check framework's result.
 */
int main() {
  TestUtcpSwitchFollowsTheBuild();
  return prvsly::test::Finish();
}
