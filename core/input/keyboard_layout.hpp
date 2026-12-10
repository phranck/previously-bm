/**
 * @file keyboard_layout.hpp
 * @brief Types a key through a keyboard layout: the character a key types on
 *        a U.K., German, Swiss German, French, Italian, Spanish, Swedish or
 *        U.S. keyboard, with Shift and AltGr, and what a dead key and the key
 *        after it type together.
 *
 * The F12 menu types every entry through it (`interface/f12/front/menu_front.cpp`),
 * in the layout the setting `keyboard` names (`PRVSLY_SETTING_KEYBOARD` in
 * `core/settings/settings.h`). The keys come from
 * `keyboard_layout_table.hpp`, which `tools/keyboard-layouts/generate.py`
 * writes from xkeyboard-config.
 *
 * Pure, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_INPUT_KEYBOARD_LAYOUT_HPP_
#define PRVSLY_CORE_INPUT_KEYBOARD_LAYOUT_HPP_

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace prvsly::input {

/// The U.S. layout's index in `kLayoutNames`: `0`. It is the default, and
/// the one a layout name nobody knows falls back to.
inline constexpr std::size_t kUsLayout = 0;

/**
 * @brief The layout XKB and Raspberry Pi Imager give a name.
 * @param xkb XKB's name of a layout, as `"de"`; any text.
 * @return Its index in `kLayoutNames`, or `std::nullopt` for a name that is
 *         none of its layouts, the empty one among them.
 */
[[nodiscard]] std::optional<std::size_t> LayoutNamed(std::string_view xkb);

/** @brief The characters one key press types: none, one or two. */
struct TypedCharacters {
  /// The most a key press types: `2`, a dead key's own character and the
  /// character of the key after it, where the two compose into nothing.
  static constexpr std::size_t kMost = 2;
  /// The characters, the first `count` of them in the order they are typed;
  /// all `0` by default.
  std::array<char32_t, kMost> code_points{};
  /// How many it holds, `0` to `kMost`; `0`, nothing typed, by default.
  std::size_t count = 0;
};

/**
 * @brief Types keys through one layout, keeping a dead key until the key
 *        after it.
 *
 * A dead key types nothing at once. The key after it decides:
 * - a character the two compose into (`kCompositions`) is typed in its place;
 * - the same dead key again, or the space bar, types the dead key's own
 *   character;
 * - another dead key types the first one's own character and waits in its
 *   place;
 * - any other character types the dead key's own character and then itself;
 * - a key that types no character, Return or an arrow among them, drops it.
 * A modifier's own key leaves it waiting. Caps Lock is not followed.
 */
class KeyboardTyping {
 public:
  /**
   * @brief Starts in a layout with no dead key waiting.
   * @param layout The layout's index in `kLayoutNames`; one past its end
   *        types as `kUsLayout`. `kUsLayout` by default.
   */
  explicit KeyboardTyping(std::size_t layout = kUsLayout) noexcept;

  /**
   * @brief Switches to a layout and drops a dead key that waits.
   * @param layout The layout's index in `kLayoutNames`; one past its end
   *        types as `kUsLayout`.
   */
  void Use(std::size_t layout) noexcept;

  /**
   * @brief The layout it types through.
   * @return Its index in `kLayoutNames`.
   */
  [[nodiscard]] std::size_t Layout() const { return m_Layout; }

  /** @brief Drops a dead key that waits, as an entry losing the keyboard does. */
  void Forget() { m_Waiting = 0; }

  /**
   * @brief Types a pressed key.
   * @param usage The key's USB HID usage, any.
   * @param modifiers The keyboard's modifier byte (`PRVSLY_MODIFIER_*` in
   *        `core/input/usages.h`) as the key is pressed. Shift on either
   *        side picks the key's upper level, the right Alt is AltGr, and
   *        Control on either side types nothing and drops a dead key that
   *        waits.
   * @return What the key types, as the class's description says.
   */
  [[nodiscard]] TypedCharacters Type(unsigned usage, unsigned modifiers);

 private:
  /// The layout's index in `kLayoutNames`; `kUsLayout` by default.
  std::size_t m_Layout = kUsLayout;
  /// The waiting dead key's own character; `0`, none, by default.
  char32_t m_Waiting = 0;
};

}  // namespace prvsly::input

#endif  // PRVSLY_CORE_INPUT_KEYBOARD_LAYOUT_HPP_
