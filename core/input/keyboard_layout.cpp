/**
 * @file keyboard_layout.cpp
 * @brief Types a key through a keyboard layout, as `keyboard_layout.hpp`
 *        describes.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/input/keyboard_layout.hpp"

#include "core/input/held_keys.hpp"
#include "core/input/keyboard_layout_table.hpp"
#include "core/input/usages.h"
#include "core/memory/span_at.hpp"

#include <algorithm>
#include <span>
#include <tuple>

namespace prvsly::input {

namespace {

/// Shift on either side, which picks a key's upper level.
constexpr unsigned kShift = PRVSLY_MODIFIER_LEFT_SHIFT | PRVSLY_MODIFIER_RIGHT_SHIFT;
/// Control on either side, with which a key types nothing.
constexpr unsigned kControl = PRVSLY_MODIFIER_LEFT_CONTROL | PRVSLY_MODIFIER_RIGHT_CONTROL;
/// AltGr, the right Alt, which picks a key's third and fourth levels.
constexpr unsigned kAltGr = PRVSLY_MODIFIER_RIGHT_ALT;
/// The level Shift adds: `1`, from a key's first level to its second, and
/// from its third to its fourth.
constexpr std::size_t kShiftLevel = 1;
/// The level AltGr adds: `2`, from a key's first two levels to its last two.
constexpr std::size_t kAltGrLevel = 2;
/// The space bar's character, after a dead key its own character.
constexpr char32_t kSpace = U' ';

/**
 * @brief What a key types at a level in a layout.
 * @param layout The layout's index in `kLayoutKeys`, below its size.
 * @param usage The key's USB HID usage, any.
 * @param level The level, below `kLayoutLevels`.
 * @return The key's symbol there; none for a usage outside the table.
 */
KeySymbol SymbolOf(std::size_t layout, unsigned usage, std::size_t level) {  // NOLINT(bugprone-easily-swappable-parameters): the table's order, layout, key, level, as `kLayoutKeys` holds them
  if (usage < kLayoutFirstUsage || usage - kLayoutFirstUsage >= kLayoutUsages) {
    return {};
  }
  const auto &keys = At(std::span{kLayoutKeys}, layout);
  return At(std::span{At(std::span{keys}, usage - kLayoutFirstUsage)}, level);
}

/**
 * @brief What a dead key and the character after it compose into.
 * @param dead The dead key's own character.
 * @param base The character after it.
 * @return The composed character, or `std::nullopt` where `kCompositions`
 *         has none for the two.
 */
std::optional<char32_t> ComposedOf(char32_t dead, char32_t base) {
  const auto order = [](const Composition &composition, const std::tuple<char32_t, char32_t> &key) {
    return std::tie(composition.dead, composition.base) < key;
  };
  const std::tuple<char32_t, char32_t> key{dead, base};
  const auto found = std::lower_bound(kCompositions.begin(), kCompositions.end(), key, order);
  if (found == kCompositions.end() || found->dead != dead || found->base != base) {
    return std::nullopt;
  }
  return found->typed;
}

/**
 * @brief Whether a usage is a modifier's own key, Shift or AltGr among them.
 * @param usage The key's USB HID usage, any.
 * @return `true` from `::input::kFirstModifierUsage` for its
 *         `::input::kModifierCount` modifiers.
 */
bool IsModifier(unsigned usage) {
  return usage >= ::input::kFirstModifierUsage && usage - ::input::kFirstModifierUsage < ::input::kModifierCount;
}

/**
 * @brief The characters a key press types, from one or two.
 * @param first The first character.
 * @param second The second, or `0` for none.
 * @return Them, in that order.
 */
TypedCharacters Typed(char32_t first, char32_t second = 0) {
  TypedCharacters typed;
  At(std::span{typed.code_points}, typed.count++) = first;
  if (second != 0) {
    At(std::span{typed.code_points}, typed.count++) = second;
  }
  return typed;
}

}  // namespace

std::optional<std::size_t> LayoutNamed(std::string_view xkb) {
  const auto found = std::find_if(kLayoutNames.begin(), kLayoutNames.end(),
                                  [xkb](const LayoutName &name) { return name.xkb == xkb; });
  if (found == kLayoutNames.end()) {
    return std::nullopt;
  }
  return static_cast<std::size_t>(found - kLayoutNames.begin());
}

KeyboardTyping::KeyboardTyping(std::size_t layout) noexcept { Use(layout); }

void KeyboardTyping::Use(std::size_t layout) noexcept {
  m_Layout = layout < kLayoutKeys.size() ? layout : kUsLayout;
  m_Waiting = 0;
}

TypedCharacters KeyboardTyping::Type(unsigned usage, unsigned modifiers) {  // NOLINT(bugprone-easily-swappable-parameters): the key, then the modifiers held, as USB HID reports them and `keyboard_layout.hpp` documents
  if (IsModifier(usage)) {
    return {};
  }
  const char32_t waiting = m_Waiting;
  m_Waiting = 0;
  if ((modifiers & kControl) != 0) {
    return {};
  }
  const std::size_t level = ((modifiers & kShift) != 0 ? kShiftLevel : 0) + ((modifiers & kAltGr) != 0 ? kAltGrLevel : 0);
  const KeySymbol symbol = SymbolOf(m_Layout, usage, level);
  if (symbol.code_point == 0) {
    return {};
  }
  if (symbol.dead) {
    if (waiting == 0) {
      m_Waiting = symbol.code_point;
      return {};
    }
    if (waiting == symbol.code_point) {
      return Typed(waiting);
    }
    m_Waiting = symbol.code_point;
    return Typed(waiting);
  }
  if (waiting == 0) {
    return Typed(symbol.code_point);
  }
  if (symbol.code_point == kSpace) {
    return Typed(waiting);
  }
  if (const std::optional<char32_t> composed = ComposedOf(waiting, symbol.code_point)) {
    return Typed(*composed);
  }
  return Typed(waiting, symbol.code_point);
}

}  // namespace prvsly::input
