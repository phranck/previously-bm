//
// input_test.cpp
//
// Tests the desktop simulator's keyboard and mouse (boards/desktop/input/):
// key changes come out in order and count as held once taken, the mouse is
// there only once used and gives its movement once, and a text typed a key
// at a time, three frames held and three let go. The US keyboard's keys are
// core/input/us_layout_test.cpp's.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "boards/desktop/input/sim_input.hpp"
#include "boards/desktop/input/us_typing.hpp"
#include "core/input/usages.h"
#include "core/testing/check.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace {

using prvsly::desktop::SimInput;
using prvsly::desktop::Typist;
using prvsly::test::Check;

constexpr const char *kName = "desktop input";

void TestKeys() {
  SimInput input;
  constexpr std::uint8_t kUsageA = 0x04;
  (void)input.Push({.usage = PRVSLY_USAGE_LEFT_SHIFT, .pressed = true});
  (void)input.Push({.usage = kUsageA, .pressed = true});
  Check(!input.Down(kUsageA), kName, "a key isn't held before the emulator takes it");
  const std::optional<input::KeyChange> first = input.Next();
  const std::optional<input::KeyChange> second = input.Next();
  Check(first && first->usage == PRVSLY_USAGE_LEFT_SHIFT && second && second->usage == kUsageA && !input.Next(), kName,
        "key changes come out in order");
  Check(input.Down(kUsageA) && input.Modifiers() == PRVSLY_MODIFIER_LEFT_SHIFT, kName, "and count as held once taken");
}

void TestMouse() {
  SimInput input;
  Check(!input.TakeMouse(), kName, "no mouse before it is used");
  input.Move({.dx = 3, .dy = -2, .buttons = 1});
  input.Move({.dx = 1, .dy = 1, .buttons = 1});
  const std::optional<input::MouseMotion> moved = input.TakeMouse();
  Check(moved && moved->dx == 4 && moved->dy == -1 && moved->buttons == 1, kName, "the movement adds up");
  const std::optional<input::MouseMotion> again = input.TakeMouse();
  Check(again && again->dx == 0 && again->dy == 0 && again->buttons == 1, kName, "and is given once, the buttons stay");
}

void TestTyping() {
  SimInput input;
  Typist typist;
  typist.Start("a\tB\\n");
  std::vector<std::pair<int, input::KeyChange>> changes;
  for (int frame = 1; frame <= 20; ++frame) {
    typist.Step(input);
    while (const std::optional<input::KeyChange> change = input.Next()) {
      changes.emplace_back(frame, *change);
    }
  }
  constexpr std::uint8_t kUsageB = 0x05;
  const std::vector<std::pair<int, input::KeyChange>> expected{
      {1, {.usage = 0x04, .pressed = true}},
      {4, {.usage = 0x04, .pressed = false}},
      {7, {.usage = PRVSLY_USAGE_LEFT_SHIFT, .pressed = true}},
      {7, {.usage = kUsageB, .pressed = true}},
      {10, {.usage = kUsageB, .pressed = false}},
      {10, {.usage = PRVSLY_USAGE_LEFT_SHIFT, .pressed = false}},
      {13, {.usage = PRVSLY_USAGE_RETURN, .pressed = true}},
      {16, {.usage = PRVSLY_USAGE_RETURN, .pressed = false}},
  };
  bool same = changes.size() == expected.size();
  for (std::size_t index = 0; same && index < changes.size(); ++index) {
    same = changes.at(index).first == expected.at(index).first &&
           changes.at(index).second.usage == expected.at(index).second.usage &&
           changes.at(index).second.pressed == expected.at(index).second.pressed;
  }
  Check(same, kName, "a text typed a key every six frames, Shift around a capital, the tab left out, \\n as Return");
  Check(!typist.Typing(), kName, "and done");
}

}  // namespace

int main() {
  TestKeys();
  TestMouse();
  TestTyping();
  return prvsly::test::Finish();
}
