/**
 * @file mcp_switch_test.cpp
 * @brief Tests the MCP switch in test and release builds.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/f12/menu_input.hpp"

namespace {

/** @brief The Network panel offers MCP only for a test build. */
void TestMcpSwitchFollowsTheBuild() {
  const prvsly::f12::Control *control = prvsly::f12::ControlOf(prvsly::f12::PanelId::Network, prvsly::f12::Setting::Mcp);
  prvsly::f12::MenuValues values;
  prvsly::test::Check(control != nullptr && control->kind == prvsly::f12::Kind::Switch && control->label == "MCP Server" &&
                          control->effect == prvsly::f12::Effect::AtOnce && control->enabled == prvsly::f12::Enabled::TestBuild,
                      "MCP switch", "the switch names its build restriction");
#if PRVSLY_TEST_API
  constexpr bool kExpected = true;
#else
  constexpr bool kExpected = false;
#endif
  prvsly::test::Check(control != nullptr && prvsly::f12::IsEnabled(*control, values) == kExpected, "MCP switch",
                      "the switch is enabled exactly in a test build");
}

}  // namespace

/** @brief Runs the build-specific MCP switch test. @return The check framework's result. */
int main() {
  TestMcpSwitchFollowsTheBuild();
  return prvsly::test::Finish();
}
