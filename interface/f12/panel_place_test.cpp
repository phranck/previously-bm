//
// panel_place_test.cpp
//
// Tests where a panel of the Control Board stands (interface/f12/panel_place.hpp):
// at its layout's place until it is moved, at a stored place while it lies
// wholly inside the picture there and at its layout's place again once it
// does not, dragged by as much as the pointer moved and kept inside the
// picture, and its place written into the settings and read back.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/settings/settings_table.hpp"
#include "core/testing/check.hpp"
#include "interface/f12/panel_place.hpp"

#include <cstddef>
#include <cstring>
#include <limits>
#include <optional>
#include <set>
#include <string_view>

namespace {

using prvsly::f12::DraggedPlace;
using prvsly::f12::kPictureHeight;
using prvsly::f12::kPictureWidth;
using prvsly::f12::MenuSize;
using prvsly::f12::PanelDrag;
using prvsly::f12::PanelFrame;
using prvsly::f12::PanelId;
using prvsly::f12::PanelLayout;
using prvsly::f12::PanelPlaceKey;
using prvsly::f12::PanelPlaceTextOf;
using prvsly::f12::PanelShift;
using prvsly::f12::ParsePanelPlace;
using prvsly::nextstep::Point;
using prvsly::nextstep::Rect;
using prvsly::test::Check;

constexpr const char *kName = "f12 panel place";
/// The mockup's picture, the smallest the menu's is.
constexpr MenuSize kSmallest{.width = kPictureWidth, .height = kPictureHeight};
/// The largest picture, the NeXT screen's size.
constexpr MenuSize kLargest{.width = prvsly::f12::kAreaWidthMax, .height = prvsly::f12::kAreaHeightMax};
/// A panel laid out at a fraction, which `Snapped()` puts on 300, 51 and 200 by 150.
constexpr PanelLayout kLayout{.frame = {.left = 300.4F, .top = 50.6F, .width = 200.0F, .height = 150.0F}};
/// Where `kLayout`'s frame stands on whole pixels.
constexpr Rect kLaidOut{.left = 300, .top = 51, .width = 200, .height = 150};

/**
 * @brief Whether two rectangles are the same.
 * @param one A rectangle.
 * @param other Another.
 * @return `true` where every side matches.
 */
bool Same(const Rect &one, const Rect &other) {
  return one.left == other.left && one.top == other.top && one.width == other.width && one.height == other.height;
}

/**
 * @brief Whether two places are the same.
 * @param one A place.
 * @param other Another.
 * @return `true` where both the column and the row match.
 */
bool Same(Point one, Point other) { return one.column == other.column && one.row == other.row; }

void TestFrame() {
  Check(Same(PanelFrame(kLayout, std::nullopt, kSmallest), kLaidOut), kName, "a panel never moved stands where its layout puts it");
  Check(Same(PanelFrame(kLayout, Point{.column = 10, .row = 20}, kSmallest), {.left = 10, .top = 20, .width = 200, .height = 150}),
        kName, "a moved panel stands at its place, as large as its layout makes it");
  Check(Same(PanelFrame(kLayout, Point{.column = 600, .row = 450}, kSmallest), {.left = 600, .top = 450, .width = 200, .height = 150}),
        kName, "a place that puts the panel against the picture's right and bottom edges still fits");
}

void TestFallback() {
  const Point wide{.column = 900, .row = 600};
  Check(Same(PanelFrame(kLayout, wide, kLargest), {.left = 900, .top = 600, .width = 200, .height = 150}), kName,
        "a place in the largest picture holds there");
  Check(Same(PanelFrame(kLayout, wide, kSmallest), kLaidOut), kName,
        "the same place in a smaller picture, where the panel would reach past its edge, falls back to the layout's");
  Check(Same(PanelFrame(kLayout, Point{.column = 601, .row = 0}, kSmallest), kLaidOut) &&
            Same(PanelFrame(kLayout, Point{.column = 0, .row = 451}, kSmallest), kLaidOut),
        kName, "one pixel past the right or the bottom edge falls back");
  Check(Same(PanelFrame(kLayout, Point{.column = -1, .row = 0}, kSmallest), kLaidOut) &&
            Same(PanelFrame(kLayout, Point{.column = 0, .row = -1}, kSmallest), kLaidOut),
        kName, "a place left of or above the picture falls back");
}

void TestShift() {
  const Rect moved = PanelFrame(kLayout, Point{.column = 10, .row = 20}, kSmallest);
  Check(Same(PanelShift(kLayout, moved), Point{.column = -290, .row = -31}), kName,
        "a moved panel's parts are drawn shifted by as much as its frame moved");
  Check(Same(PanelShift(kLayout, kLaidOut), Point{}), kName, "a panel at its layout's place is not shifted");
}

void TestDrag() {
  const PanelDrag drag{.panel = PanelId::Disks, .frame = kLaidOut, .pressed = {.column = 350, .row = 60}};
  Check(Same(DraggedPlace(drag, {.column = 360, .row = 80}, kSmallest), Point{.column = 310, .row = 71}), kName,
        "a dragged panel moves by as much as the pointer moved since the press");
  Check(Same(DraggedPlace(drag, {.column = 350, .row = 60}, kSmallest), Point{.column = 300, .row = 51}), kName,
        "the pointer back where it was pressed puts the panel back where it was");
  Check(Same(DraggedPlace(drag, {.column = -500, .row = -500}, kSmallest), Point{}), kName,
        "dragged past the left and the top, the panel stops at the picture's corner");
  Check(Same(DraggedPlace(drag, {.column = 5000, .row = 5000}, kSmallest), Point{.column = 600, .row = 450}), kName,
        "dragged past the right and the bottom, it stops against those edges, wholly inside the picture");
  Check(Same(DraggedPlace(drag, {.column = 5000, .row = 5000}, kLargest), Point{.column = 920, .row = 682}), kName,
        "a larger picture gives it more room");
}

void TestText() {
  const prvsly::TextLine text = PanelPlaceTextOf({.column = 312, .row = 60});
  Check(std::string_view{text.CString()} == "312,60", kName, "a place is written as its column, a comma and its row");
  const std::optional<Point> back = ParsePanelPlace(text.CString());
  Check(back && Same(*back, Point{.column = 312, .row = 60}), kName, "and read back as the same place");
  Check(ParsePanelPlace("0,0") && Same(*ParsePanelPlace("0,0"), Point{}), kName, "the picture's corner is a place");
  bool none = true;
  for (const char *bad : {"", ",", "312", "312,", ",60", "-1,5", "5,-1", "3,4x", "1,2,3", " 1,2", "1, 2", "a,b", "99999999999,1"}) {
    none = none && !ParsePanelPlace(bad);
  }
  Check(none && !ParsePanelPlace(nullptr), kName, "anything but two whole numbers from 0 with a comma between is no place");
}

void TestKeys() {
  Check(std::string_view{PanelPlaceKey(PanelId::Disks)} == "panel_disks_at" &&
            std::string_view{PanelPlaceKey(PanelId::Administration)} == "panel_administration_at",
        kName, "each panel's place has a key of its own, named after the panel");
  std::set<std::string_view> keys;
  bool fit = true;
  for (std::size_t panel = 0; panel < prvsly::f12::kPanelCount; ++panel) {
    const char *key = PanelPlaceKey(static_cast<PanelId>(panel));
    keys.insert(key);
    fit = fit && std::strlen(key) <= prvsly::SettingsTable::kKeyLengthMax;
  }
  Check(keys.size() == prvsly::f12::kPanelCount && fit, kName, "the keys differ, and each fits the settings file's keys");
  Check(PanelPlaceTextOf({.column = std::numeric_limits<int>::max(), .row = std::numeric_limits<int>::max()}).View().size() <=
            prvsly::SettingsTable::kValueLengthMax,
        kName, "the longest place fits the settings file's values");
}

}  // namespace

int main() {
  TestFrame();
  TestFallback();
  TestShift();
  TestDrag();
  TestText();
  TestKeys();
  return prvsly::test::Finish();
}
