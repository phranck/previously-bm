//
// script_line_test.cpp
//
// Tests a line of the desktop simulator's script (boards/desktop/script/
// script_line.hpp): the frame, the command and its argument, text typed
// with its own blanks, lines left out, and the key, mouse, web UI and F12
// commands' arguments.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "boards/desktop/script/script_line.hpp"
#include "core/testing/check.hpp"

#include <optional>

namespace {

using prvsly::desktop::F12Closing;
using prvsly::desktop::ReadF12Closing;
using prvsly::desktop::ReadKeyArgument;
using prvsly::desktop::ReadMouseArgument;
using prvsly::desktop::ReadScriptLine;
using prvsly::desktop::ReadWebUiRequest;
using prvsly::desktop::ScriptCommand;
using prvsly::desktop::ScriptLine;
using prvsly::desktop::WebUiRequest;
using prvsly::test::Check;

constexpr const char *kName = "desktop script";

void TestLines() {
  const std::optional<ScriptLine> shot = ReadScriptLine("1200 shot monitor.ppm");
  Check(shot && shot->frame == 1200 && shot->command == ScriptCommand::kShot && shot->argument == "monitor.ppm", kName,
        "the frame, the command and its argument");
  const std::optional<ScriptLine> typed = ReadScriptLine("1210 type  two  blanks\\n");
  Check(typed && typed->command == ScriptCommand::kType && typed->argument == " two  blanks\\n", kName,
        "text typed keeps its own blanks after the first");
  const std::optional<ScriptLine> quit = ReadScriptLine("1801 quit");
  Check(quit && quit->command == ScriptCommand::kQuit && quit->argument.empty(), kName, "a command without an argument");
  Check(!ReadScriptLine("") && !ReadScriptLine("# a comment") && !ReadScriptLine("12x shot a.ppm") &&
            !ReadScriptLine("100 dance") && !ReadScriptLine("100"),
        kName, "an empty line, a comment, no frame, an unknown or no command are left out");
}

void TestArguments() {
  const auto key = ReadKeyArgument("0x45 1");
  const auto decimal = ReadKeyArgument("40 0");
  Check(key && key->usage == 0x45 && key->pressed && decimal && decimal->usage == 40 && !decimal->pressed, kName,
        "a key's usage in hexadecimal or decimal, pressed or let go");
  Check(!ReadKeyArgument("0x45") && !ReadKeyArgument("F12 1"), kName, "no key without both");
  const auto mouse = ReadMouseArgument("-5 12 1");
  Check(mouse && mouse->dx == -5 && mouse->dy == 12 && mouse->buttons == 1 && !ReadMouseArgument("1 2"), kName,
        "the mouse's movement and buttons");
  Check(ReadWebUiRequest("reboot") == WebUiRequest::kReboot && ReadWebUiRequest("reboot-at-once") == WebUiRequest::kRebootAtOnce &&
            ReadWebUiRequest("coldstart") == WebUiRequest::kColdStart && !ReadWebUiRequest("dance") && !ReadWebUiRequest("reboot-at"),
        kName, "the web UI's requests");
  const std::optional<ScriptLine> f12 = ReadScriptLine("1200 f12 power-off");
  Check(f12 && f12->command == ScriptCommand::kF12 && ReadF12Closing(f12->argument) == F12Closing::kPowerOff &&
            ReadF12Closing("close") == F12Closing::kClose && ReadF12Closing("restart-next") == F12Closing::kRestartNext &&
            ReadF12Closing("restart-previously") == F12Closing::kRestartPreviously && !ReadF12Closing("restart") &&
            !ReadF12Closing(""),
        kName, "what the Control Board closes with");
}

}  // namespace

int main() {
  TestLines();
  TestArguments();
  return prvsly::test::Finish();
}
