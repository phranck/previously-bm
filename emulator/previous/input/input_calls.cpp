/**
 * @file input_calls.cpp
 * @brief The keyboards and the mouse given to the NeXT (`next_input.h`), and
 *        Previous's keymap calls.
 *
 * Previous's SDL front end takes SDL's events (`src/gui-sdl/sdlevent.c`,
 * `sdlkeymap.c`); here the machine's keyboards and mice are read once a
 * tick (`host/input.h`). A key goes to the NeXT through the queue, one a
 * tick (`key_queue.hpp`), as the key the NeXT has in its place
 * (`key_codes.hpp`), on the NeXT's own keyboard or on Apple's ADB keyboard
 * where a Turbo has one. The mouse goes to the NeXT's own mouse, Apple's,
 * or Previous's tablet. Only the keymap calls something that is built makes
 * are here.
 *
 * Previous's own shortcuts are not used: the Control Board does what they
 * do, so their keys are `0`. Only Previous's SDL front end, which is not
 * built, would act on them (`shortcut.c`); `previous.cfg` keeps them.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/input/next_input.h"

#include "core/input/held_keys.hpp"
#include "core/input/usages.h"
#include "core/memory/span_at.hpp"
#include "emulator/previous/input/key_codes.hpp"
#include "emulator/previous/input/key_name.hpp"
#include "emulator/previous/input/key_queue.hpp"
#include "emulator/previous/input/mouse_scale.hpp"
#include "host/input.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include <configuration.h>
// Previous's headers here declare C functions without saying so.
extern "C" {
#include <adb.h>
#include <keymap.h>
#include <kms.h>
#include <tablet.h>
}

namespace {

/// The share of a USB mouse's counts the NeXT's own mouse takes: `0.75`,
/// three quarters, as Previous's SDL front end has it (`sdlevent.c`).
/// `GiveMouse` multiplies Previous's `fLinScale` by it for the NeXT's own
/// mouse.
constexpr float kNextMouseFactor = 0.75F;
/// The share Apple's ADB mouse takes, at 100 counts an inch: `1.0`, all of
/// them. `GiveMouse` uses it where the keyboard is Apple's
/// (`AppleKeyboard()`).
constexpr float kAppleMouseFactor = 1.0F;
/// The left mouse button's bit in what `prvsly_mouse_read()` gives: `0x1`
/// (`host/input.h`). It is the button the NeXT gets as its left one, or the
/// tablet as its pen's tip.
constexpr unsigned kLeftButton = 0x1U;
/// The right one's: `0x2`. The middle button, `0x4`, goes nowhere.
constexpr unsigned kRightButton = 0x2U;
/// Where the modifiers' usages end: `0xE8`, `input::kFirstModifierUsage`
/// plus `input::kModifierCount`. `GiveKey` drops every usage from here on.
constexpr unsigned kEndOfModifiers = input::kFirstModifierUsage + input::kModifierCount;

/**
 * @brief What the NeXT's keyboard and mouse hold; only the emulator's thread
 *        touches it, as the admin's power key is a request the emulator takes
 *        up (`prvsly_next_request_power_key()`).
 */
struct NextInput {
  /// Keys waiting for the NeXT, at most `prvsly::KeyQueue::kCapacity`;
  /// empty at the start.
  prvsly::KeyQueue queue;
  /// The mouse's scale, and what rounding lost; nothing lost at the start.
  prvsly::MouseScale mouse;
  /// The keys the NeXT holds, by usage: `true` while held, all `false` at
  /// the start and after `Keymap_Init()`. `GiveKey` drops the release of a
  /// key that is `false` here, and `prvsly_next_release_keys()` releases
  /// every key that is `true`.
  std::array<bool, input::kUsageCount> down{};
  /// The modifier byte the NeXT holds, `0x00` to `0xFF`, bits as
  /// `core/input/usages.h` names them; `0` at the start and after
  /// `Keymap_Init()`. The NeXT's own keyboard gets it with every key.
  unsigned modifiers = 0;
  /// Whether Caps Lock is on, which holds the NeXT's left Shift; `false` at
  /// the start and after `Keymap_Init()`. Each press turns it over.
  bool caps_lock = false;
  /// The mouse buttons the NeXT holds, as `prvsly_mouse_read()` gives them,
  /// `0` to `7`; `0` at the start. A bit that changes gives the NeXT a press
  /// or a release.
  unsigned buttons = 0;
  /// Whether the menu key was pressed since `prvsly_next_menu_requested()`
  /// last looked; `false` at the start.
  bool menu = false;
  /// Whether the power key was pressed since
  /// `prvsly_next_power_requested()` last looked; `false` at the start.
  bool power = false;
  /// The last key name `Keymap_GetKeyName()` gave; empty at the start.
  prvsly::KeyName name{};
};

/// The NeXT's keyboard and mouse.
NextInput s_Input;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the NeXT's one keyboard and mouse, see above

/**
 * @brief Whether the NeXT's keyboard is Apple's, over ADB: a Turbo's with
 *        Previous's ADB setting.
 *
 * Previous's `bADB` comes from `previous.cfg`, `false` by default; a
 * machine chosen in the Control Board sets it `true` for a Turbo and `false` for
 * any other (`Configuration_SetSystemDefaults` in `configuration.c`, called
 * by `WriteNextSettings()` in `emulator/previous/machine/next_settings.hpp`).
 * It decides where keys, mouse moves and buttons go,
 * which mouse factor applies, and how fast the queue gives keys
 * (`prvsly::KeyQueue::Next`).
 *
 * @return `true` if `bADB` and `bTurbo` are both set, `false` otherwise.
 */
bool AppleKeyboard() {
  return ConfigureParams.System.bADB && ConfigureParams.System.bTurbo;
}

/**
 * @brief Whether Command and Alternate are swapped (Previous's setting).
 *
 * Previous's `bSwapCmdAlt` is `false` by default, and the Control Board's Machine
 * panel's Swap Command and Alternate turns it over
 * (`interface/f12/menu_settings.hpp`).
 *
 * @return `true` if they are: the Windows keys are then Alternate on the
 *         NeXT's keyboard and Option on Apple's, and the Alt keys Command
 *         and the Apple key. `false` if not.
 */
bool Swapped() {
  return ConfigureParams.Keyboard.bSwapCmdAlt;
}

/**
 * @brief The NeXT's own keyboard's modifier bits now.
 * @return The bits as `prvsly::NextModifiers()` gives them for the modifiers
 *         and Caps Lock held, Previous's `NEXTKEY_MOD_*`.
 */
std::uint8_t Modifiers() {
  return prvsly::NextModifiers(s_Input.modifiers, s_Input.caps_lock, Swapped());
}

/**
 * @brief Gives a key to the NeXT's own keyboard.
 *
 * A modifier's press or release gives the NeXT the new modifier bits with
 * no key (`NEXTKEY_NONE`). A press of Caps Lock turns it over and does the
 * same; its release gives nothing. Any other key goes as the NeXT's key in
 * its place (`prvsly::NextKey()`), with the modifier bits, and a key with
 * none is dropped. Previous's `kms_keydown` (`kms.c`) gives the NeXT's
 * power key to its clock chip as a request to power down
 * (`rtc_request_power_down`).
 *
 * @param change The key, below `kEndOfModifiers`, and whether it was pressed.
 */
void GiveNextKey(input::KeyChange change) {
  const unsigned usage = change.usage;
  if (usage >= input::kFirstModifierUsage) {
    // The NeXT gets the new set of modifiers with no key.
    const unsigned bit = 1U << (usage - input::kFirstModifierUsage);
    s_Input.modifiers = change.pressed ? (s_Input.modifiers | bit) : (s_Input.modifiers & ~bit);
    if (change.pressed) {
      kms_keydown(Modifiers(), NEXTKEY_NONE);
    } else {
      kms_keyup(Modifiers(), NEXTKEY_NONE);
    }
    return;
  }
  if (usage == PRVSLY_USAGE_CAPS_LOCK) {
    // The NeXT has no Caps Lock: Shift is held while it's on.
    if (change.pressed) {
      s_Input.caps_lock = !s_Input.caps_lock;
      kms_keydown(Modifiers(), NEXTKEY_NONE);
    }
    return;
  }
  const std::optional<std::uint8_t> key = prvsly::NextKey(usage);
  if (!key.has_value()) {
    return;
  }
  if (change.pressed) {
    kms_keydown(Modifiers(), *key);
  } else {
    kms_keyup(Modifiers(), *key);
  }
}

/**
 * @brief Gives a key to the NeXT; a release of a key it doesn't hold is
 *        left out.
 *
 * On Apple's keyboard (`AppleKeyboard()`) the key goes as Apple's key in
 * its place (`prvsly::AppleKey()`) to Previous's `adb_keydown` or
 * `adb_keyup`, and a key Apple's keyboard has none for is dropped; on the
 * NeXT's own it goes through `GiveNextKey`.
 *
 * @param change The key, any usage, and whether it was pressed. A usage
 *        from `kEndOfModifiers` on is dropped.
 */
void GiveKey(input::KeyChange change) {
  if (change.usage >= kEndOfModifiers) {
    return;
  }
  bool &down = prvsly::At(std::span{s_Input.down}, change.usage);
  if (!change.pressed && !down) {
    return;
  }
  down = change.pressed;
  if (!AppleKeyboard()) {
    GiveNextKey(change);
    return;
  }
  const std::optional<std::uint8_t> key = prvsly::AppleKey(change.usage, Swapped());
  if (!key.has_value()) {
    return;
  }
  if (change.pressed) {
    adb_keydown(*key);
  } else {
    adb_keyup(*key);
  }
}

/**
 * @brief Gives a mouse button to the NeXT's mouse or tablet.
 * @param tablet `true` if the tablet has it, which gets the left button
 *        with `tip` `1` and the right one with `tip` `0`
 *        (`tablet_pen_button` in Previous's `tablet.c`); `false` for the
 *        mouse, Apple's where the keyboard is Apple's, the NeXT's own
 *        otherwise.
 * @param left `true` for the left button, `false` for the right one.
 * @param pressed `true` if it is held now, `false` if it was let go.
 */
void GiveButton(bool tablet, bool left, bool pressed) {
  if (tablet) {
    tablet_pen_button(left ? 1 : 0, pressed ? 1 : 0);
  } else if (AppleKeyboard()) {
    adb_mouse_button(left, pressed);
  } else {
    kms_mouse_button(left, pressed);
  }
}

/**
 * @brief Gives the mouse's move and buttons to the NeXT: to Previous's
 *        tablet as they are, where it has one, or scaled to its mouse.
 *
 * The tablet has them while Previous's `nTabletType` is not `0`,
 * `TABLET_NONE`, its default, and Previous's tablet is on
 * (`bTabletEnabled`, which `tablet.c` sets); only `previous.cfg` sets the
 * type. For the mouse the move is scaled by Previous's `fLinScale` times
 * `kAppleMouseFactor` or `kNextMouseFactor`, and by its `fExpScale`
 * (`prvsly::MouseScale`). `fLinScale` is `1.0` by default, Previous keeps it
 * from `0.01` to `10.0`, and the Control Board's mouse speed sets `0.5`, `0.75`,
 * `1.0`, `1.5` or `2.0` (`next::kMouseSpeeds` in
 * `core/next/next_choices.hpp`); `fExpScale` is `0.75` by
 * default, from `0.5` to `1.0`, and set only in `previous.cfg`.
 *
 * @param move The move, in the USB mouse's counts; `0` either way moves
 *        nothing.
 * @param buttons The buttons held, `0` to `7` as `prvsly_mouse_read()`
 *        gives them; only `kLeftButton` and `kRightButton` reach the NeXT,
 *        and only when they change.
 */
void GiveMouse(prvsly::MouseMove move, unsigned buttons) {
  const unsigned changed = buttons ^ s_Input.buttons;
  s_Input.buttons = buttons;
  const bool tablet = ConfigureParams.Tablet.nTabletType != 0 && bTabletEnabled;
  if (!tablet && (move.dx != 0 || move.dy != 0)) {
    const float factor = AppleKeyboard() ? kAppleMouseFactor : kNextMouseFactor;
    move = s_Input.mouse.Scale(move, {.linear = ConfigureParams.Mouse.fLinScale * factor,
                                      .exponent = ConfigureParams.Mouse.fExpScale});
  }
  if (move.dx != 0 || move.dy != 0) {
    if (tablet) {
      tablet_pen_move(move.dx, move.dy, 0, 0);
    } else if (AppleKeyboard()) {
      adb_mouse_move(move.dx, move.dy);
    } else {
      kms_mouse_move(move.dx, move.dy);
    }
  }
  if ((changed & kLeftButton) != 0) {
    GiveButton(tablet, true, (buttons & kLeftButton) != 0);
  }
  if ((changed & kRightButton) != 0) {
    GiveButton(tablet, false, (buttons & kRightButton) != 0);
  }
}

/**
 * @brief The next key from the machine's keyboards for the queue.
 *
 * A press of `PRVSLY_USAGE_POWER` or `PRVSLY_MENU_KEY` on the way is noted
 * for `prvsly_next_power_requested()` or `prvsly_next_menu_requested()`,
 * and their releases and any usage from `input::kUsageCount` on are
 * dropped; none of them goes to the queue.
 *
 * @return The next key event (`prvsly_key_event` in `host/input.h`) for the
 *         queue, or `std::nullopt` once none waits.
 */
std::optional<input::KeyChange> ReadKey() {
  int usage = 0;
  int pressed = 0;
  while (prvsly_key_event(&usage, &pressed) != 0) {
    if (usage == PRVSLY_USAGE_POWER) {
      s_Input.power = s_Input.power || pressed != 0;
      continue;
    }
    if (usage == PRVSLY_MENU_KEY) {
      s_Input.menu = s_Input.menu || pressed != 0;
      continue;
    }
    if (usage >= 0 && static_cast<unsigned>(usage) < input::kUsageCount) {
      return input::KeyChange{.usage = static_cast<std::uint8_t>(usage), .pressed = pressed != 0};
    }
  }
  return std::nullopt;
}

/**
 * @brief Takes a flag, which is then down again.
 * @param flag The flag, `true` or `false`; `false` afterwards.
 * @return `1` if it was `true`, `0` if not.
 */
int Take(bool &flag) {
  const bool was = flag;
  flag = false;
  return was ? 1 : 0;
}

}  // namespace

extern "C" {

void prvsly_next_input_poll() {
  s_Input.queue.Fill(ReadKey);
  const std::optional<input::KeyChange> key = s_Input.queue.Next(AppleKeyboard());
  if (key.has_value()) {
    GiveKey(*key);
  }
  int dx = 0;
  int dy = 0;
  int buttons = 0;
  if (prvsly_mouse_read(&dx, &dy, &buttons) != 0) {
    GiveMouse({.dx = dx, .dy = dy}, static_cast<unsigned>(buttons));
  }
}

int prvsly_next_menu_requested() {
  return Take(s_Input.menu);
}

int prvsly_next_power_requested() {
  return Take(s_Input.power);
}

void prvsly_next_press_power_key() { prvsly_next_tap_key(PRVSLY_USAGE_F10); }

void prvsly_next_tap_key(int usage) {
  if (usage < 0 || static_cast<unsigned>(usage) >= input::kUsageCount) {
    return;
  }
  const auto key = static_cast<std::uint8_t>(usage);
  const std::array tap = {input::KeyChange{.usage = key, .pressed = true},
                          input::KeyChange{.usage = key, .pressed = false}};
  static_cast<void>(s_Input.queue.PushAll(tap));
}

void prvsly_next_release_keys() {
  s_Input.queue.Clear();
  for (unsigned usage = 0; usage < input::kUsageCount; ++usage) {
    if (prvsly::At(std::span{s_Input.down}, usage)) {
      s_Input.queue.Push({.usage = static_cast<std::uint8_t>(usage), .pressed = false});
    }
  }
}

/**
 * @brief The NeXT holds no key: a machine starts or is reset.
 *
 * Previous calls it at each cold reset (`reset.c`) and when a change of
 * its settings asks for the keymap again (`change.c`). The keys waiting in
 * the queue and the mouse buttons held stay.
 */
void Keymap_Init() {
  s_Input.down.fill(false);
  s_Input.modifiers = 0;
  s_Input.caps_lock = false;
}

/** @brief Previous's shortcuts have no keys, `0` each: the menu does what
 *         they do. Previous calls it as it sets its defaults
 *         (`Configuration_SetDefault` in `configuration.c`). */
void Keymap_InitShortcutDefaultKeys() {
  std::ranges::fill(ConfigureParams.Shortcut.withoutModifier, 0);
  std::ranges::fill(ConfigureParams.Shortcut.withModifier, 0);
}

/**
 * @brief A shortcut's key from its name in `previous.cfg`, as Previous reads
 *        its settings (`cfgopts.c`).
 * @param name The name: the key's number in decimal, or in hexadecimal after
 *        `prvsly::kKeyNamePrefix`; only its leading digits count. `NULL` is
 *        none.
 * @return The key, any `int`, as `prvsly::KeyFromName()` reads it; `0` for
 *         none or a name that does not start with a number.
 */
int Keymap_GetKeyFromName(const char *name) {
  return name == nullptr ? 0 : prvsly::KeyFromName(name);
}

/**
 * @brief A shortcut key's name for `previous.cfg`, as Previous saves its
 *        settings (`cfgopts.c`).
 * @param keycode The key; `0` for none.
 * @return `prvsly::KeyNameOf()` of the key, every digit of it, or `""` for
 *         none; the next call writes over it.
 */
const char *Keymap_GetKeyName(int keycode) {
  if (keycode == 0) {
    return "";
  }
  s_Input.name = prvsly::KeyNameOf(keycode);
  return s_Input.name.data();
}

}  // extern "C"
