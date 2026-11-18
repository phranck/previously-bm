//
// input_test.cpp
//
// Tests the keyboards and the mouse as the NeXT's
// (emulator/previous/input/key_codes.hpp, key_queue.hpp, mouse_scale.hpp):
// USB keys as the NeXT's own keys and as Apple's, A among them, whose ADB
// code is 0; the modifiers as the NeXT's bits, with Command and Alternate
// swapped or not; keys given one a tick, an ADB keyboard's one every third,
// the queue's capacity and clearing, a tap taken whole or not at all, and
// the queue filled from the keyboards' with no release lost; and the mouse
// scaled, accelerated, what rounding loses kept, and a move bounded.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/input/held_keys.hpp"
#include "core/input/key_change_queue.hpp"
#include "core/input/usages.h"
#include "core/testing/check.hpp"
#include "emulator/previous/input/key_codes.hpp"
#include "emulator/previous/input/key_name.hpp"
#include "emulator/previous/input/key_queue.hpp"
#include "emulator/previous/input/mouse_scale.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>

extern "C" {
#include <adb.h>
#include <kms.h>
}

namespace {

using prvsly::AppleKey;
using prvsly::KeyQueue;
using prvsly::MouseMove;
using prvsly::MouseScale;
using prvsly::NextKey;
using prvsly::NextModifiers;
using prvsly::test::Check;

constexpr unsigned kUsageA = 0x04;          ///< A.
constexpr unsigned kUsageB = 0x05;          ///< B.
constexpr unsigned kUsageF1 = 0x3A;         ///< F1.
constexpr unsigned kUsageNonUsHash = 0x32;  ///< The key beside Return on some keyboards, which neither NeXT keyboard has.
constexpr unsigned kUsageMenu = 0x65;       ///< The Menu key.
constexpr unsigned kUsageLeftAlt = 0xE2;    ///< Left Alt.
constexpr unsigned kUsageLeftGui = 0xE3;    ///< Left Windows or Command.
constexpr unsigned kUsageRightControl = 0xE4;  ///< Right Control.
constexpr unsigned kUsageRightShift = 0xE5;    ///< Right Shift.
constexpr unsigned kUsageRightGui = 0xE7;      ///< Right Windows.
constexpr unsigned kBeyondUsages = 300;        ///< No usage at all.

/**
 * @brief Whether a lookup found a key code.
 * @param found The lookup's result.
 * @param code The code.
 * @return True if it found that code.
 */
bool Is(std::optional<std::uint8_t> found, unsigned code) {
  return found.has_value() && *found == code;
}

void TestNextKeys() {
  const char *name = "NeXT keys";
  Check(Is(NextKey(kUsageA), NEXTKEY_a) && Is(NextKey(PRVSLY_USAGE_RETURN), NEXTKEY_RETURN) &&
            Is(NextKey(PRVSLY_USAGE_BACKSPACE), NEXTKEY_DELETE),
        name, "a key is the NeXT's key in its place");
  Check(Is(NextKey(PRVSLY_USAGE_F10), NEXTKEY_POWER) && Is(NextKey(PRVSLY_USAGE_DELETE), NEXTKEY_POWER) &&
            Is(NextKey(kUsageF1), NEXTKEY_BRGHTNESS_DOWN) && Is(NextKey(PRVSLY_USAGE_HOME), NEXTKEY_VOLUME_UP),
        name, "F10 and Delete are Power, F1 brightness down, Home volume up");
  Check(!NextKey(kUsageNonUsHash) && !NextKey(PRVSLY_USAGE_LEFT_CONTROL) && !NextKey(PRVSLY_USAGE_CAPS_LOCK) &&
            !NextKey(kBeyondUsages),
        name, "a key the NeXT hasn't, a modifier, Caps Lock and no usage at all are none");
}

void TestAppleKeys() {
  const char *name = "Apple keys";
  Check(Is(AppleKey(kUsageA, false), APPLEKEY_a), name, "A, whose code is 0, is a key");
  Check(Is(AppleKey(kUsageLeftGui, false), APPLEKEY_APPLE_LEFT) && Is(AppleKey(kUsageRightGui, false), APPLEKEY_APPLE_LEFT) &&
            Is(AppleKey(kUsageLeftAlt, false), APPLEKEY_OPTION_LEFT),
        name, "Windows is Command and Alt is Option");
  Check(Is(AppleKey(kUsageLeftGui, true), APPLEKEY_OPTION_LEFT) && Is(AppleKey(kUsageLeftAlt, true), APPLEKEY_APPLE_LEFT),
        name, "and the other way round when swapped");
  Check(Is(AppleKey(PRVSLY_USAGE_LEFT_CONTROL, false), APPLEKEY_CTL_LEFT) &&
            Is(AppleKey(kUsageRightControl, false), APPLEKEY_HELP) &&
            Is(AppleKey(kUsageRightShift, false), APPLEKEY_SHIFT_LEFT) &&
            Is(AppleKey(PRVSLY_USAGE_CAPS_LOCK, false), APPLEKEY_CAPS_LOCK) && Is(AppleKey(kUsageMenu, false), APPLEKEY_HELP),
        name, "the modifiers, Caps Lock and the Menu key are keys of their own");
  Check(!AppleKey(kUsageNonUsHash, false) && !AppleKey(kBeyondUsages, false), name, "a key Apple's keyboard hasn't is none");
}

void TestModifiers() {
  const char *name = "modifiers";
  Check(NextModifiers(0, false, false) == 0, name, "none held, no bits");
  Check(NextModifiers(PRVSLY_MODIFIER_LEFT_CONTROL, false, false) == NEXTKEY_MOD_META &&
            NextModifiers(PRVSLY_MODIFIER_RIGHT_CONTROL, false, false) == NEXTKEY_MOD_META,
        name, "either Control is the NeXT's Control");
  Check(NextModifiers(0, true, false) == NEXTKEY_MOD_LSHIFT &&
            NextModifiers(PRVSLY_MODIFIER_RIGHT_SHIFT, false, false) == NEXTKEY_MOD_RSHIFT,
        name, "Caps Lock holds the left Shift, and each Shift is its own");
  Check(NextModifiers(PRVSLY_MODIFIER_LEFT_GUI, false, false) == NEXTKEY_MOD_LCTRL &&
            NextModifiers(PRVSLY_MODIFIER_RIGHT_ALT, false, false) == NEXTKEY_MOD_RALT,
        name, "Windows is Command and Alt is Alternate");
  Check(NextModifiers(PRVSLY_MODIFIER_LEFT_ALT, false, false) == NEXTKEY_MOD_LALT &&
            NextModifiers(PRVSLY_MODIFIER_RIGHT_GUI, false, false) == NEXTKEY_MOD_RCTRL,
        name, "on either side");
  Check(NextModifiers(PRVSLY_MODIFIER_LEFT_GUI, false, true) == NEXTKEY_MOD_LALT &&
            NextModifiers(PRVSLY_MODIFIER_LEFT_ALT, false, true) == NEXTKEY_MOD_LCTRL &&
            NextModifiers(PRVSLY_MODIFIER_RIGHT_GUI, false, true) == NEXTKEY_MOD_RALT &&
            NextModifiers(PRVSLY_MODIFIER_RIGHT_ALT, false, true) == NEXTKEY_MOD_RCTRL,
        name, "and the other way round when swapped");
  Check(NextModifiers(PRVSLY_MODIFIER_LEFT_SHIFT | PRVSLY_MODIFIER_RIGHT_GUI, false, false) ==
            (NEXTKEY_MOD_LSHIFT | NEXTKEY_MOD_RCTRL),
        name, "several at once");
}

void TestQueue() {
  const char *name = "queue";
  KeyQueue queue;
  Check(!queue.Next(false), name, "nothing waits, nothing comes");
  queue.Push({.usage = kUsageA, .pressed = true});
  queue.Push({.usage = kUsageA, .pressed = false});
  const std::optional<input::KeyChange> first = queue.Next(false);
  const std::optional<input::KeyChange> second = queue.Next(false);
  Check(first && first->usage == kUsageA && first->pressed && second && !second->pressed && !queue.Next(false), name,
        "one a tick, in order");
  KeyQueue adb;
  adb.Push({.usage = kUsageA, .pressed = true});
  adb.Push({.usage = kUsageB, .pressed = true});
  const bool adb_first = adb.Next(true).has_value();
  const bool adb_waits = !adb.Next(true) && !adb.Next(true);
  const std::optional<input::KeyChange> adb_second = adb.Next(true);
  Check(adb_first && adb_waits && adb_second && adb_second->usage == kUsageB, name, "an ADB keyboard's one every third tick");
  for (unsigned key = 0; key <= KeyQueue::kCapacity; ++key) {
    queue.Push({.usage = kUsageA, .pressed = true});
  }
  unsigned given = 0;
  while (queue.Next(false)) {
    ++given;
  }
  Check(given == KeyQueue::kCapacity, name, "what is pushed past its capacity is dropped");
  queue.Push({.usage = kUsageA, .pressed = true});
  queue.Clear();
  Check(!queue.Next(false), name, "cleared, nothing waits");
}

/**
 * @brief A tap that finds a place for its press but not its release goes in
 *        not at all, so its key never stays down.
 */
void TestTap() {
  const char *name = "tap";
  KeyQueue queue;
  for (std::size_t waiting = 1; waiting < KeyQueue::kCapacity; ++waiting) {
    queue.Push({.usage = kUsageA, .pressed = true});
  }
  const std::array tap = {input::KeyChange{.usage = kUsageB, .pressed = true},
                          input::KeyChange{.usage = kUsageB, .pressed = false}};
  const bool queued = queue.PushAll(tap);
  input::HeldKeys next;
  while (const std::optional<input::KeyChange> key = queue.Next(false)) {
    next.Apply(*key);
  }
  Check(!queued && !next.Down(kUsageB), name, "one place left: neither the press nor the release goes in");
  Check(queue.PushAll(tap) && queue.Next(false) && queue.Next(false) && !queue.Next(false), name,
        "with places for both, both go in");
}

/// The places of the keyboards' queue `TestFill` fills: `128`, so it holds
/// more changes than `KeyQueue` has places for.
constexpr std::size_t kKeyboardPlaces = 128;

/**
 * @brief A key held as its keyboard goes is let go on the NeXT, though the
 *        keyboards' queue was full and the emulator's too.
 *
 * Taking every change waiting at once would drop what doesn't fit in
 * `KeyQueue`, A's release among it, and the NeXT would hold A.
 */
void TestFill() {
  const char *name = "fill";
  input::KeyChangeQueue<kKeyboardPlaces> keyboards;
  static_cast<void>(keyboards.Push({.usage = kUsageA, .pressed = true}));
  for (std::size_t typed = 0; typed < kKeyboardPlaces; ++typed) {
    static_cast<void>(keyboards.Push({.usage = kUsageB, .pressed = true}));
    static_cast<void>(keyboards.Push({.usage = kUsageB, .pressed = false}));
  }
  static_cast<void>(keyboards.Push({.usage = kUsageA, .pressed = false}));

  KeyQueue queue;
  input::HeldKeys next;
  const auto read = [&keyboards] { return keyboards.Pop(); };
  for (std::size_t tick = 0; tick < kKeyboardPlaces + KeyQueue::kCapacity; ++tick) {
    queue.Fill(read);
    if (const std::optional<input::KeyChange> key = queue.Next(false)) {
      next.Apply(*key);
    }
  }
  Check(!next.Down(kUsageA) && !next.Down(kUsageB), name,
        "the NeXT gets A let go, though both queues were full when the keyboard went");
  Check(!keyboards.Pop() && !queue.Next(false), name, "and nothing waits any more");
}

void TestMouse() {
  const char *name = "mouse";
  MouseScale same;
  const MouseMove moved = same.Scale({.dx = 3, .dy = -2}, {.linear = 1.0F, .exponent = 1.0F});
  Check(moved.dx == 3 && moved.dy == -2, name, "a scale of 1 leaves a move as it is");
  MouseScale slow;
  int total = 0;
  for (int step = 0; step < 4; ++step) {
    total += slow.Scale({.dx = 1, .dy = 0}, {.linear = 0.75F, .exponent = 1.0F}).dx;
  }
  Check(total == 3, name, "what rounding loses comes with the next moves: four counts at 3/4 are 3");
  MouseScale back;
  const int first = back.Scale({.dx = -1, .dy = 0}, {.linear = 0.75F, .exponent = 1.0F}).dx;
  const int second = back.Scale({.dx = -1, .dy = 0}, {.linear = 0.75F, .exponent = 1.0F}).dx;
  Check(first == 0 && second == -1, name, "leftwards too, rounded towards 0");
  MouseScale fast;
  Check(fast.Scale({.dx = 2, .dy = 0}, {.linear = 1.0F, .exponent = 2.0F}).dx == 4, name,
        "with an exponent of 2, a move is multiplied by its size as well");
  MouseScale huge;
  const MouseMove bounded = huge.Scale({.dx = 1000, .dy = -1000}, {.linear = 1e6F, .exponent = 1.0F});
  Check(bounded.dx == 32767 && bounded.dy == -32767, name, "a move is bounded to 32767 either way");
}

}  // namespace

void TestKeyNames() {
  const char *name = "key names";
  const auto text = [](int keycode) { return std::string{prvsly::KeyNameOf(keycode).data()}; };
  prvsly::test::Check(text(0x5) == "0x05" && text(0x1E) == "0x1E", name, "two hex digits at least, upper case");
  prvsly::test::Check(text(0x123456) == "0x123456" && text(-1) == "0xFFFFFFFF", name,
                      "every digit of a large number, and a negative one as its 32 bits");
  bool round_trip = true;
  for (const int keycode : {0x05, 0x123456, std::numeric_limits<int>::max(), -1, std::numeric_limits<int>::min()}) {
    round_trip = round_trip && prvsly::KeyFromName(prvsly::KeyNameOf(keycode).data()) == keycode;
  }
  prvsly::test::Check(round_trip, name, "every name reads back as the key it was written from");
  prvsly::test::Check(prvsly::KeyFromName("42") == 42 && prvsly::KeyFromName("0x1Fz") == 0x1F &&
                          prvsly::KeyFromName("") == 0 && prvsly::KeyFromName("x") == 0,
                      name, "decimal without the prefix, only the leading digits, and 0 without a number");
}

int main() {
  TestNextKeys();
  TestAppleKeys();
  TestModifiers();
  TestQueue();
  TestTap();
  TestFill();
  TestMouse();
  TestKeyNames();
  return prvsly::test::Finish();
}
