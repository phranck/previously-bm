/**
 * @file held_keys.hpp
 * @brief Which keys are held, by USB HID usage, and the modifier byte.
 *
 * The kernel's USB keyboards and the test API's web keyboard each keep
 * one: the keys are written on one core and read on another (the USB
 * interrupt on core 0, the emulator on core 1), so every key is an atomic
 * flag (SEI CERT CON02-C). The modifier byte follows from the eight
 * modifier usages.
 *
 * Pure, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_INPUT_HELD_KEYS_HPP_
#define PRVSLY_CORE_INPUT_HELD_KEYS_HPP_

#include "core/input/usages.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace input {

/// The USB HID keyboard usages: `256`, `0` to `255`, a byte's range.
/// `HeldKeys` and `KeyState` keep one flag for each, and so does the
/// emulator for the keys the NeXT holds (`NextInput::down` in
/// `emulator/previous/input/input_calls.cpp`). The emulator drops a key
/// event at or above it, and the test API's key request takes usages below
/// it (`TestApiKey()` in `interface/test-api/testapi.hpp`).
constexpr unsigned kUsageCount = 256;
/// The first modifier's usage, left control: `0xE0`
/// (`PRVSLY_USAGE_LEFT_CONTROL`); the eight modifiers follow up to `0xE7`.
/// `HeldKeys::Modifiers()` and `KeyState` turn the modifier byte's bit `n`
/// into usage `0xE0` plus `n` and back, and the emulator gives a usage from
/// here on to the NeXT's keyboard as a modifier (`GiveNextKey` in
/// `emulator/previous/input/input_calls.cpp`).
constexpr unsigned kFirstModifierUsage = PRVSLY_USAGE_LEFT_CONTROL;
/// The modifiers: `8`, one bit each in the modifier byte. The emulator gives
/// the NeXT no usage from `kFirstModifierUsage` plus this, `0xE8`, on
/// (`GiveKey` in `emulator/previous/input/input_calls.cpp`).
constexpr unsigned kModifierCount = 8;
/// The first usage that is a key: `4`. `0` is none and `1` to `3` are a
/// keyboard's error codes. `KeyState` takes no usage below it as a key, and
/// the test API's key request takes usages from it
/// (`TestApiKey()` in `interface/test-api/testapi.hpp`).
constexpr unsigned kFirstKeyUsage = 4;

/**
 * @brief A key pressed or released.
 *
 * The USB keyboards, the test API and the desktop simulator each queue
 * them for the emulator, which gives them to the NeXT one a tick
 * (`prvsly_key_event` in `host/input.h`).
 */
struct KeyChange {
  /// Its USB HID usage, from `0` to `255`; `0`, no key, by default.
  std::uint8_t usage = 0;
  /// `true` if the key was pressed, `false`, the default, if it was
  /// released.
  bool pressed = false;
};

/**
 * @brief The keys held.
 *
 * The USB keyboards' union keeps one (`KeyState`), as do the test API
 * (`interface/test-api/testapi.cpp`) and the desktop simulator
 * (`boards/desktop/input/sim_input.hpp`). The emulator's menu asks them,
 * through `prvsly_key_down` and `prvsly_key_modifiers` (`host/input.h`),
 * whether a key is still held, for its key repeat, and which modifiers are
 * held, for Shift and Control (`src/port/osd.c`).
 */
class HeldKeys {
public:
  /**
   * @brief Notes a key pressed or released.
   * @param change The key, any usage from `0` to `255`, and how.
   */
  void Apply(const KeyChange &change) {
    m_Held.at(change.usage).store(change.pressed, std::memory_order_relaxed);
  }

  /**
   * @brief Whether a key is held.
   * @param usage Its USB HID usage, any; outside `0` to `255`, none is held.
   * @return `true` if held, `false` otherwise.
   */
  [[nodiscard]] bool Down(unsigned usage) const {
    return usage < kUsageCount && m_Held.at(usage).load(std::memory_order_relaxed);
  }

  /**
   * @brief The modifier byte.
   * @return One bit a modifier held, left control in bit `0`, as
   *         `core/input/usages.h` names them, from `0x00` to `0xFF`.
   */
  [[nodiscard]] std::uint8_t Modifiers() const {
    unsigned modifiers = 0;
    for (unsigned bit = 0; bit < kModifierCount; bit++) {
      if (Down(kFirstModifierUsage + bit)) {
        modifiers |= 1U << bit;
      }
    }
    return static_cast<std::uint8_t>(modifiers);
  }

private:
  /// One flag a usage, `true` while that key is held; all `false` at the
  /// start.
  std::array<std::atomic<bool>, kUsageCount> m_Held{};
};

}  // namespace input

#endif  // PRVSLY_CORE_INPUT_HELD_KEYS_HPP_
