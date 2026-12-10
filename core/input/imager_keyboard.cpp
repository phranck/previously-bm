/**
 * @file imager_keyboard.cpp
 * @brief The keyboard layout Raspberry Pi Imager wrote onto a card: see
 *        `imager_keyboard.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/input/imager_keyboard.hpp"

#include "core/input/keyboard_layout.hpp"
#include "core/text/yaml_line.hpp"

namespace prvsly::input {

namespace {

/// The key whose lines below hold the keyboard: `"keyboard:"`.
constexpr std::string_view kKeyboardKey = "keyboard:";
/// The key of its layout: `"layout:"`.
constexpr std::string_view kLayoutKey = "layout:";

}  // namespace

std::optional<ImagerKeyboard> ImagerKeyboard::Read(std::string_view text) {
  std::optional<std::size_t> keyboard;  // the indent of the first `keyboard:` while its lines are read
  for (std::string_view rest = text; !rest.empty();) {
    const YamlLine line = TakeYamlLine(rest);
    if (line.text.empty()) {
      continue;
    }
    if (keyboard && line.indent <= *keyboard) {
      // The keyboard's lines have ended without a layout.
      return std::nullopt;
    }
    if (keyboard && line.text.starts_with(kLayoutKey)) {
      ImagerKeyboard found;
      const std::optional<std::size_t> size = ReadYamlValue(YamlValueAfter(line.text, kLayoutKey), found.m_Name);
      if (!size || *size == 0) {
        return std::nullopt;
      }
      found.m_nName = *size;
      return found;
    }
    if (!keyboard && line.text == kKeyboardKey) {
      keyboard = line.indent;
    }
  }
  return std::nullopt;
}

std::optional<std::size_t> ImagerKeyboard::Layout() const { return LayoutNamed(Name()); }

}  // namespace prvsly::input
