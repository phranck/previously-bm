/**
 * @file window.cpp
 * @brief A window of the kit: see `window.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/window.hpp"

#include "interface/nextstep/frame.hpp"
#include "interface/nextstep/pictures.hpp"
#include "interface/nextstep/text.hpp"

#include "prvsly_kit_pictures.hpp"
#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <cstdint>
#include <span>

namespace prvsly::nextstep {

namespace {

/// From the frame's outer edge to the bar: the frame line and the ledge.
constexpr int kBarInset = kit::kFrameLine + kit::kTitleLedge;
/// From the bar's edge to the title's room: the inset, a button and the gap.
constexpr int kTitleRoomInset = kit::kTitleInset + kit::kWindowButton + kit::kTitleGap;
/// How much an attention panel's shadow darkens what it falls on: 35
/// percent black, the shadow's `rgba(0,0,0,.35)`, as a share of
/// `kFullCoverage`, rounded.
constexpr std::uint8_t kAskShadowCoverage = 89;

/**
 * @brief A state's color stops.
 * @param state Whether the window is in front.
 * @return `kit::kTitleActive` or `kit::kTitleInactive`.
 */
std::span<const kit::ColorStop> StopsOf(WindowState state) {
  switch (state) {
    case WindowState::Active:
      return kit::kTitleActive;
    case WindowState::Inactive:
      break;
  }
  return kit::kTitleInactive;
}

/**
 * @brief Draws the face and the frame line round it.
 * @param canvas Where.
 * @param frame The window.
 */
void DrawFrame(Canvas &canvas, const Rect &frame) {
  canvas.Fill(frame, Color565(kit::kLight));
  DrawFrameLine(canvas, frame);
}

/**
 * @brief Draws the title, centered in the room between the buttons.
 * @param canvas Where.
 * @param bar The bar.
 * @param title UTF-8.
 */
void DrawTitle(Canvas &canvas, const Rect &bar, std::string_view title) {
  const TextStyle style{.weight = Weight::Bold, .size = kit::kTextSize, .color = kit::kWhite};
  const int room_left = bar.left + kTitleRoomInset;
  const int room = bar.width - (kSides * kTitleRoomInset);
  const float slack = std::max(0.0F, static_cast<float>(room) - TextWidth(title, style));
  // The line is the kit's, centered in the bar's rows above its shadow.
  const float line_top =
      static_cast<float>(bar.top) + (static_cast<float>(kit::kTitleBar - kit::kLine) / static_cast<float>(kSides));
  DrawText(canvas,
           {.column = static_cast<float>(room_left) + (slack / static_cast<float>(kSides)),
            .row = BaselineRow({.top = line_top, .height = kit::kLine}, style)},
           title, style);
}

/**
 * @brief Draws the title bar's rows in a state's color stops.
 * @param canvas Where.
 * @param frame The window or the panel the bar stands in.
 * @param state Whether it is the one in front.
 * @return The bar, for what stands on it.
 */
Rect DrawBar(Canvas &canvas, const Rect &frame, WindowState state) {
  const Rect bar = TitleBarOf(frame);
  for (const kit::ColorStop &stop : StopsOf(state)) {
    canvas.Fill({.left = bar.left, .top = bar.top + stop.start, .width = bar.width, .height = stop.end - stop.start},
                Color565(stop.color));
  }
  return bar;
}

/**
 * @brief The row a bar's buttons stand on.
 * @param bar The bar.
 * @return Their top row: centered in the bar's rows above its shadow.
 */
int ButtonTop(const Rect &bar) { return bar.top + ((kit::kTitleBar - kit::kWindowButton) / kSides); }

/**
 * @brief Where the close button stands on a bar.
 * @param bar The bar.
 * @return The button, at the bar's right inset.
 */
Rect CloseButtonIn(const Rect &bar) {
  return {.left = bar.left + bar.width - kit::kTitleInset - kit::kWindowButton,
          .top = ButtonTop(bar),
          .width = kit::kWindowButton,
          .height = kit::kWindowButton};
}

/**
 * @brief Draws the close button at a bar's right inset.
 * @param canvas Where.
 * @param bar The bar.
 */
void DrawCloseButton(Canvas &canvas, const Rect &bar) {
  const Rect button = CloseButtonIn(bar);
  DrawPicture(canvas, {.column = button.left, .row = button.top}, kit::kWbtnClose);
}

/**
 * @brief Draws an attention panel's shadow, frame, face and bar.
 * @param canvas Where.
 * @param frame The panel.
 * @return The bar, for what stands on it.
 */
Rect DrawPanel(Canvas &canvas, const Rect &frame) {
  // The shadow first, so the panel covers the part of it under the panel:
  // what shows is a strip down the right and one along the foot.
  const Rect shadow{.left = frame.left + kPanelShadowOffset,
                    .top = frame.top + kPanelShadowOffset,
                    .width = frame.width,
                    .height = frame.height};
  for (int row = shadow.top; row < shadow.top + shadow.height; row++) {
    for (int column = shadow.left; column < shadow.left + shadow.width; column++) {
      canvas.Blend({.column = column, .row = row}, {.coverage = kAskShadowCoverage});
    }
  }
  DrawFrame(canvas, frame);
  return DrawBar(canvas, frame, WindowState::Active);
}

}  // namespace

Rect TitleBarOf(const Rect &frame) {
  return {.left = frame.left + kBarInset,
          .top = frame.top + kBarInset,
          .width = frame.width - (kSides * kBarInset),
          .height = kit::kTitleHeight};
}

Rect CloseButtonOf(const Rect &frame) { return CloseButtonIn(TitleBarOf(frame)); }

void DrawWindow(Canvas &canvas, const Rect &frame, std::string_view title, WindowState state) {
  DrawFrame(canvas, frame);
  const Rect bar = DrawBar(canvas, frame, state);
  DrawPicture(canvas, {.column = bar.left + kit::kTitleInset, .row = ButtonTop(bar)}, kit::kWbtnMini);
  DrawCloseButton(canvas, bar);
  DrawTitle(canvas, bar, title);
}

void DrawAttentionPanel(Canvas &canvas, const Rect &frame) { DrawPanel(canvas, frame); }

void DrawNotificationPanel(Canvas &canvas, const Rect &frame) { DrawCloseButton(canvas, DrawPanel(canvas, frame)); }

}  // namespace prvsly::nextstep
