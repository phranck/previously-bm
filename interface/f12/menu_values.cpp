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

void MenuValues::ClearChoice(Setting setting) { SlotOf(setting).choice = kNoChoice; }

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
  if (code_point < kFirstTyped || code_point == kDelete || !IsScalarValue(code_point)) {
    return false;
  }
  std::array<char, kUtf8BytesMax> bytes{};
  const std::size_t length = EncodeUtf8(code_point, bytes);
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
  while (slot.length > 0 && IsContinuationByte(At(std::span{slot.text}, slot.length))) {
    slot.length--;
  }
  return true;
}

int MenuValues::Rows(Setting setting) const { return SlotOf(setting).rows; }

void MenuValues::SetRows(Setting setting, int rows) { SlotOf(setting).rows = std::max(rows, 0); }

std::optional<nextstep::Point> MenuValues::PanelPlace(PanelId panel) const {
  return At(std::span{m_PanelPlaces}, static_cast<std::size_t>(panel));
}

void MenuValues::SetPanelPlace(PanelId panel, std::optional<nextstep::Point> place) {
  At(std::span{m_PanelPlaces}, static_cast<std::size_t>(panel)) = place;
}

const next::Machine &ChosenMachine(const MenuValues &values) {
  const auto chosen = static_cast<std::size_t>(values.Choice(Setting::Machine));
  return At(std::span{next::kMachines}, chosen < next::kMachines.size() ? chosen : 0);
}

}  // namespace prvsly::f12
