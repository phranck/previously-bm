/**
 * @file utcp_switch_release_test.cpp
 * @brief Tests the UTCP switch in a release build.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/f12/utcp_switch_test.hpp"

/**
 * @brief Runs the UTCP switch test with the test API disabled.
 * @return The check framework's result.
 */
int main() {
  prvsly::test::Check(prvsly::f12::UtcpSwitchMatchesBuild(), "UTCP switch", "the switch is enabled in a release build too");
  return prvsly::test::Finish();
}
