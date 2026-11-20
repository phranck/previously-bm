//
// administration_panel_test.cpp
//
// Tests the Administration panel beyond its values
// (interface/f12/administration/administration_panel.hpp): its switches as the
// menu opens, from the admin, admin_address and utcp settings and the HTTP
// admin's start counter, and the counter it resets as the menu closes where the
// web UI was switched on.
//
//   make -f scripts/build/host_tests.mk test
//
// The board's calls, Previously's settings, the admin's start counter and the
// log, are stood in for here.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/settings/settings.h"
#include "core/testing/check.hpp"
#include "interface/admin-frame/start_guard.hpp"
#include "interface/f12/administration/administration_panel.hpp"
#include "interface/f12/menu_structure.hpp"

#include <algorithm>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::f12::AdministrationPanel;
using prvsly::f12::MenuValues;
using prvsly::f12::Setting;
using prvsly::test::Check;

/** @brief What the board's calls answer, and what they were told. */
struct Board {
  std::map<std::string, std::string> settings;  ///< Previously's settings by key; none at the start.
  unsigned starts = 0;                          ///< The admin's start counter; `0` at the start.
  int starts_read = 0;                          ///< How often the counter was read; `0` at the start.
  int reset_answer = 1;                         ///< What `prvsly_admin_reset_starts()` answers: `1` once written, the default, `0` for a card that refused.
  int resets = 0;                               ///< How often the counter was reset; `0` at the start.
  std::vector<std::string> logged;              ///< The log's lines; none at the start.
};

/// The board the panel talks to; each test starts it anew (`Board{}`).
Board s_Board;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): what the stand-ins below answer

}  // namespace

extern "C" {

const char *prvsly_setting_text(const char *name, const char *fallback) {
  const auto found = s_Board.settings.find(name);
  return found == s_Board.settings.end() ? fallback : found->second.c_str();
}

unsigned prvsly_admin_starts(void) {
  ++s_Board.starts_read;
  return s_Board.starts;
}

int prvsly_admin_reset_starts(void) {
  ++s_Board.resets;
  return s_Board.reset_answer;
}

void prvsly_log(const char *message) { s_Board.logged.emplace_back(message); }

}  // extern "C"

namespace {

/**
 * @brief Whether the log holds a line with some text.
 * @param text What the line holds.
 * @return `true` if one does.
 */
bool Logged(std::string_view text) {
  return std::any_of(s_Board.logged.begin(), s_Board.logged.end(),
                     [text](const std::string &line) { return line.find(text) != std::string::npos; });
}

/** @brief The switches open on the settings, and a menu that changed nothing writes nothing. */
void TestTheMenuOpensOnTheSettings() {
  const char *name = "show";
  s_Board = Board{};
  AdministrationPanel panel;
  MenuValues values;
  panel.Show(values);
  Check(values.On(Setting::WebUi) && values.On(Setting::AdminAddress) && values.On(Setting::Utcp), name,
        "without settings the web UI, its address at start and UTCP are on, their defaults");
  panel.Write(values);
  Check(s_Board.resets == 0 && s_Board.logged.empty(), name, "a menu that changed nothing resets nothing");
  s_Board.settings[PRVSLY_SETTING_ADMIN] = PRVSLY_SWITCH_OFF;
  s_Board.settings[PRVSLY_SETTING_ADMIN_ADDRESS] = PRVSLY_SWITCH_OFF;
  s_Board.settings[PRVSLY_SETTING_UTCP] = PRVSLY_SWITCH_OFF;
  s_Board.starts_read = 0;
  panel.Show(values);
  Check(!values.On(Setting::WebUi) && !values.On(Setting::AdminAddress) && !values.On(Setting::Utcp), name,
        "the admin, admin_address and utcp settings switched off show their switches off");
  Check(s_Board.starts_read == 0, name, "and the counter is not read while the admin is not wanted");
}

/** @brief The counter keeps the web UI's switch off until it is switched on, which resets it as the menu closes. */
void TestTheCounterHoldsTheWebUiOffUntilItIsSwitchedOn() {
  const char *name = "admin starts";
  s_Board = Board{};
  s_Board.starts = prvsly::admin::kStartsLimit;
  AdministrationPanel panel;
  MenuValues values;
  panel.Show(values);
  Check(!values.On(Setting::WebUi), name, "an admin the counter keeps off shows its switch off");
  values.SetOn(Setting::WebUi, true);
  panel.Write(values);
  Check(s_Board.resets == 1 && s_Board.logged.empty(), name, "switching it on sets the counter back as the menu closes");
  s_Board.reset_answer = 0;
  panel.Show(values);
  values.SetOn(Setting::WebUi, true);
  panel.Write(values);
  Check(Logged(PRVSLY_ADMIN_STARTS_FILE " could not be written"), name, "and the log hears of a counter the card did not take");
  s_Board = Board{};
  panel.Show(values);
  values.SetOn(Setting::WebUi, false);
  panel.Write(values);
  Check(s_Board.resets == 0, name, "a web UI on as the menu opened leaves the counter, however it closes");
}

}  // namespace

int main() {
  TestTheMenuOpensOnTheSettings();
  TestTheCounterHoldsTheWebUiOffUntilItIsSwitchedOn();
  return prvsly::test::Finish();
}
