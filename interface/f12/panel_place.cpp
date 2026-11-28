/**
 * @file panel_place.cpp
 * @brief Where a panel of the F12 menu stands: see `panel_place.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/panel_place.hpp"

#include "core/memory/span_at.hpp"
#include "core/settings/settings.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <span>
#include <string_view>
#include <system_error>

namespace prvsly::f12 {

namespace {

/// Between a place's column and its row in the settings file: `','`.
constexpr char kPlaceSeparator = ',';

/// Each panel's key, in `PanelId`'s order.
constexpr std::array<const char *, kPanelCount> kPlaceKeys{
    PRVSLY_SETTING_PANEL_INFO_AT,    PRVSLY_SETTING_PANEL_DISKS_AT,          PRVSLY_SETTING_PANEL_MACHINE_AT,
    PRVSLY_SETTING_PANEL_STARTUP_AT, PRVSLY_SETTING_PANEL_DISPLAY_AT,        PRVSLY_SETTING_PANEL_SOUND_AT,
    PRVSLY_SETTING_PANEL_NETWORK_AT, PRVSLY_SETTING_PANEL_ADMINISTRATION_AT, PRVSLY_SETTING_PANEL_COOLING_AT,
};

/**
 * @brief Whether a frame lies wholly inside the picture.
 * @param frame The frame.
 * @param area The picture's size.
 * @return `true` where none of its pixels lies outside.
 */
bool Fits(const nextstep::Rect &frame, MenuSize area) {
  return frame.left >= 0 && frame.top >= 0 && frame.width <= area.width - frame.left && frame.height <= area.height - frame.top;
}

/**
 * @brief Reads a whole number from `0` in decimal.
 * @param digits The text, all of it the number.
 * @return The number; none for empty text, any other character than a digit,
 *         and a number too large for an `int`.
 */
std::optional<int> ReadWhole(std::string_view digits) {
  if (digits.empty() || !std::ranges::all_of(digits, [](char character) { return character >= '0' && character <= '9'; })) {
    return std::nullopt;
  }
  int number = 0;
  const std::from_chars_result read = std::from_chars(digits.data(), digits.data() + digits.size(), number);
  if (read.ec != std::errc{} || read.ptr != digits.data() + digits.size()) {
    return std::nullopt;
  }
  return number;
}

}  // namespace

nextstep::Rect PanelFrame(const PanelLayout &layout, std::optional<nextstep::Point> place, MenuSize area) {
  const nextstep::Rect laid_out = Snapped(layout.frame);
  if (!place) {
    return laid_out;
  }
  const nextstep::Rect moved{.left = place->column, .top = place->row, .width = laid_out.width, .height = laid_out.height};
  return Fits(moved, area) ? moved : laid_out;
}

nextstep::Point PanelShift(const PanelLayout &layout, const nextstep::Rect &frame) {
  const nextstep::Rect laid_out = Snapped(layout.frame);
  return {.column = frame.left - laid_out.left, .row = frame.top - laid_out.top};
}

nextstep::Point DraggedPlace(const PanelDrag &drag, nextstep::Point tip, MenuSize area) {
  const int column = drag.frame.left + (tip.column - drag.pressed.column);
  const int row = drag.frame.top + (tip.row - drag.pressed.row);
  return {.column = std::clamp(column, 0, std::max(0, area.width - drag.frame.width)),
          .row = std::clamp(row, 0, std::max(0, area.height - drag.frame.height))};
}

std::optional<nextstep::Point> ParsePanelPlace(const char *text) {
  if (text == nullptr) {
    return std::nullopt;
  }
  const std::string_view value{text};
  const std::size_t separator = value.find(kPlaceSeparator);
  if (separator == std::string_view::npos) {
    return std::nullopt;
  }
  const std::optional<int> column = ReadWhole(value.substr(0, separator));
  const std::optional<int> row = ReadWhole(value.substr(separator + 1));
  if (!column || !row) {
    return std::nullopt;
  }
  return nextstep::Point{.column = *column, .row = *row};
}

TextLine PanelPlaceTextOf(nextstep::Point place) {
  TextLine text;
  text << place.column << kPlaceSeparator << place.row;
  return text;
}

const char *PanelPlaceKey(PanelId panel) { return At(std::span{kPlaceKeys}, static_cast<std::size_t>(panel)); }

}  // namespace prvsly::f12
