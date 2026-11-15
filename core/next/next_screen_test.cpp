/**
 * @file next_screen_test.cpp
 * @brief Tests the stable name of each screen (`next_screen.hpp`), which the
 *        admin's state and `tests/pi/` read.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_screen.hpp"

#include "core/testing/check.hpp"

#include <string_view>

namespace {

using prvsly::next::Screen;
using prvsly::next::ScreenName;
using prvsly::test::Check;

/// What the tests report as: `"next screen"`.
constexpr const char *kName = "next screen";

}  // namespace

/**
 * @brief Checks every screen's name.
 * @return The check framework's result.
 */
int main() {
  Check(ScreenName(Screen{}) == std::string_view("other"), kName, "a screen is another picture by default");
  Check(ScreenName(Screen::Other) == std::string_view("other"), kName, "a picture that is neither is named other");
  Check(ScreenName(Screen::Workspace) == std::string_view("workspace"), kName, "the Workspace is named");
  Check(ScreenName(Screen::PowerPanel) == std::string_view("power_panel"), kName, "the Power panel is named");
  return prvsly::test::Finish();
}
