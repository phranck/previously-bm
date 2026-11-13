/**
 * @file mouse_sums_test.cpp
 * @brief Tests a mouse's sums (`core/input/mouse_sums.hpp`) on one thread:
 *        adds add up, a take empties the sums and keeps the buttons, and the
 *        buttons go once released.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/input/mouse_sums.hpp"
#include "core/testing/check.hpp"

namespace {

/// What the tests report as: `"mouse sums"`.
constexpr const char *kName = "mouse sums";
/// The first movement added, with the left button.
constexpr input::MouseMotion kFirst{.dx = 3, .dy = -4, .buttons = 0x1};
/// The second, with the left and the right button.
constexpr input::MouseMotion kSecond{.dx = 2, .dy = 1, .buttons = 0x3};

/**
 * @brief Whether a motion is the one expected.
 * @param motion What the sums gave.
 * @param expected What they should have given.
 * @return `true` where every field matches.
 */
bool Is(const input::MouseMotion &motion, const input::MouseMotion &expected) {
  return motion.dx == expected.dx && motion.dy == expected.dy && motion.buttons == expected.buttons;
}

}  // namespace

/**
 * @brief Adds and takes on one thread and checks each step.
 * @return The check framework's result.
 */
int main() {
  input::MouseSums sums;
  prvsly::test::Check(Is(sums.Take(), {}), kName, "new sums give no movement and no buttons");
  sums.Add(kFirst);
  sums.Add(kSecond);
  const input::MouseMotion added{.dx = kFirst.dx + kSecond.dx, .dy = kFirst.dy + kSecond.dy, .buttons = kSecond.buttons};
  prvsly::test::Check(Is(sums.Waiting(), added) && Is(sums.Waiting(), added), kName,
                      "the movement adds up, the last buttons count, and a look leaves it in place");
  prvsly::test::Check(Is(sums.Take(), added), kName, "a take gives the movement added up");
  prvsly::test::Check(Is(sums.Take(), {.dx = 0, .dy = 0, .buttons = kSecond.buttons}), kName,
                      "a take empties the sums and keeps the buttons held");
  sums.ReleaseButtons();
  prvsly::test::Check(Is(sums.Take(), {}), kName, "released buttons are no longer held");
  return prvsly::test::Finish();
}
