/**
 * @file menu_values.cpp
 * @brief Every control's present value: see `menu_values.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/menu_values.hpp"

#include "core/memory/span_at.hpp"
#include "core/text/secure_text.hpp"
#include "core/text/utf8.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

namespace prvsly::f12 {

namespace {

/// The first character that is typed rather than a control: `0x20`, the
/// space.
constexpr char32_t kFirstTyped = 0x20;
/// Delete, the one control character above the space: `0x7F`.
constexpr char32_t kDelete = 0x7F;
/// The first code point past Unicode's last: `0x110000`.
constexpr char32_t kPastUnicode = 0x110000;
/// The first and the last surrogate, which stand for no character on their
/// own: `0xD800` and `0xDFFF`.
constexpr char32_t kFirstSurrogate = 0xD800;
constexpr char32_t kLastSurrogate = 0xDFFF;  ///< As `kFirstSurrogate`.
/// The largest code point each UTF-8 length takes: one byte to `0x7F`, two
/// to `0x7FF`, three to `0xFFFF`, four beyond.
constexpr std::array<char32_t, 3> kLargestOfLength{0x7F, 0x7FF, 0xFFFF};
/// The most bytes a character takes in UTF-8: `4`.
constexpr std::size_t kLongestCharacter = 4;
/// The bits a continuation byte carries: `6`.
constexpr unsigned kContinuationBits = 6;
/// A continuation byte's marker and its mask: `0x80` under `0xC0`.
constexpr unsigned kContinuation = 0x80;
constexpr unsigned kContinuationMask = 0xC0;  ///< As `kContinuation`.
/// The low six bits a continuation byte takes of a code point: `0x3F`.
constexpr unsigned kContinuationPayload = 0x3F;
/// The first byte's marker for a character of two, three and four bytes:
/// `0xC0`, `0xE0` and `0xF0`.
constexpr std::array<unsigned, 3> kLeadMarkers{0xC0, 0xE0, 0xF0};

/**
 * @brief A character as UTF-8.
 * @param code_point A code point from `0x20`, below `0x110000` and not a
 *        surrogate.
 * @param out Where its bytes go, `kLongestCharacter` of room.
 * @return How many bytes it takes, `1` to `4`.
 */
std::size_t Encode(char32_t code_point, std::array<char, kLongestCharacter> &out) {
  if (code_point <= At(std::span{kLargestOfLength}, 0)) {
    out.front() = static_cast<char>(code_point);
    return 1;
  }
  std::size_t length = 2;
  while (length - 1 < kLargestOfLength.size() && code_point > At(std::span{kLargestOfLength}, length - 1)) {
    length++;
  }
  char32_t rest = code_point;
  for (std::size_t at = length - 1; at > 0; at--) {
    At(std::span{out}, at) = static_cast<char>(kContinuation | (rest & kContinuationPayload));
    rest >>= kContinuationBits;
  }
  out.front() = static_cast<char>(At(std::span{kLeadMarkers}, length - 2) | rest);
  return length;
}

}  // namespace

MenuValues::Slot &MenuValues::SlotOf(Setting setting) { return At(std::span{m_Slots}, static_cast<std::size_t>(setting)); }

const MenuValues::Slot &MenuValues::SlotOf(Setting setting) const {
  return At(std::span{m_Slots}, static_cast<std::size_t>(setting));
}

int MenuValues::Choice(Setting setting) const { return SlotOf(setting).choice; }

void MenuValues::SetChoice(Setting setting, int choice) {
  const int kept = std::max(choice, 0);
  const auto model = static_cast<std::size_t>(kept);
  const auto shown = static_cast<std::size_t>(Choice(Setting::Model));
  if (setting == Setting::Model && model < next::kModels.size() && shown < next::kModels.size() && model != shown) {
    At(std::span{m_Dimensions}, shown) = On(Setting::Dimension);
    SlotOf(setting).choice = kept;
    SlotOf(Setting::Dimension).on = model != next::kModels.size() - 1 && At(std::span{m_Dimensions}, model);
    return;
  }
  SlotOf(setting).choice = kept;
}

bool MenuValues::On(Setting setting) const { return SlotOf(setting).on; }

void MenuValues::SetOn(Setting setting, bool on) { SlotOf(setting).on = on; }

std::string_view MenuValues::Text(Setting setting) const {
  const Slot &slot = SlotOf(setting);
  return {slot.text.data(), slot.length};
}

bool MenuValues::SetText(Setting setting, std::string_view text) {
  if (text.size() > kTextMax) {
    return false;
  }
  Slot &slot = SlotOf(setting);
  std::ranges::copy(text, slot.text.begin());
  slot.length = text.size();
  return true;
}

void MenuValues::ClearText(Setting setting) {
  Slot &slot = SlotOf(setting);
  ClearTextSecurely(slot.text);
  slot.length = 0;
}

bool MenuValues::Type(const Control &entry, char32_t code_point) {
  if (code_point < kFirstTyped || code_point == kDelete || code_point >= kPastUnicode ||
      (code_point >= kFirstSurrogate && code_point <= kLastSurrogate)) {
    return false;
  }
  std::array<char, kLongestCharacter> bytes{};
  const std::size_t length = Encode(code_point, bytes);
  Slot &slot = SlotOf(entry.setting);
  if (slot.length + length > std::min(entry.length_max, kTextMax)) {
    return false;
  }
  if (entry.code_points_max > 0 && CountCodePoints({slot.text.data(), slot.length}) >= entry.code_points_max) {
    return false;
  }
  std::copy_n(bytes.begin(), length, std::span{slot.text}.subspan(slot.length).begin());
  slot.length += length;
  return true;
}

bool MenuValues::Erase(Setting setting) {
  Slot &slot = SlotOf(setting);
  if (slot.length == 0) {
    return false;
  }
  // The last byte, then back over the continuation bytes to the
  // character's first.
  slot.length--;
  while (slot.length > 0 &&
         (static_cast<unsigned>(static_cast<unsigned char>(At(std::span{slot.text}, slot.length))) & kContinuationMask) ==
             kContinuation) {
    slot.length--;
  }
  return true;
}

int MenuValues::Rows(Setting setting) const { return SlotOf(setting).rows; }

void MenuValues::SetRows(Setting setting, int rows) { SlotOf(setting).rows = std::max(rows, 0); }

const next::Machine &ChosenMachine(const MenuValues &values) {
  const auto chosen = static_cast<std::size_t>(values.Choice(Setting::Machine));
  return At(std::span{next::kMachines}, chosen < next::kMachines.size() ? chosen : 0);
}

}  // namespace prvsly::f12
