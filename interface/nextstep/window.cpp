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
/// How far an attention panel's shadow lies off it, right and down: `4`
/// pixels, `nx-ask .panel`'s `box-shadow` in the kit
/// (`admin/interface/nextstep.css`), which writes it as a number rather than
/// a token.
constexpr int kAskShadowOffset = 4;
/// How much the shadow darkens what it falls on: 35 percent black, the
/// shadow's `rgba(0,0,0,.35)`, as a share of `kFullCoverage`, rounded.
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
  const Rect bar{.left = frame.left + kBarInset,
                 .top = frame.top + kBarInset,
                 .width = frame.width - (kSides * kBarInset),
                 .height = kit::kTitleHeight};
  for (const kit::ColorStop &stop : StopsOf(state)) {
    canvas.Fill({.left = bar.left, .top = bar.top + stop.start, .width = bar.width, .height = stop.end - stop.start},
                Color565(stop.color));
  }
  return bar;
}

}  // namespace

void DrawWindow(Canvas &canvas, const Rect &frame, std::string_view title, WindowState state) {
  DrawFrame(canvas, frame);
  const Rect bar = DrawBar(canvas, frame, state);
  const int button_top = bar.top + ((kit::kTitleBar - kit::kWindowButton) / kSides);
  DrawPicture(canvas, {.column = bar.left + kit::kTitleInset, .row = button_top}, kit::kWbtnMini);
  DrawPicture(canvas, {.column = bar.left + bar.width - kit::kTitleInset - kit::kWindowButton, .row = button_top},
              kit::kWbtnClose);
  DrawTitle(canvas, bar, title);
}

void DrawAttentionPanel(Canvas &canvas, const Rect &frame) {
  // The shadow first, so the panel covers the part of it under the panel:
  // what shows is a strip down the right and one along the foot.
  const Rect shadow{.left = frame.left + kAskShadowOffset,
                    .top = frame.top + kAskShadowOffset,
                    .width = frame.width,
                    .height = frame.height};
  for (int row = shadow.top; row < shadow.top + shadow.height; row++) {
    for (int column = shadow.left; column < shadow.left + shadow.width; column++) {
      canvas.Blend({.column = column, .row = row}, {.coverage = kAskShadowCoverage});
    }
  }
  DrawFrame(canvas, frame);
  DrawBar(canvas, frame, WindowState::Active);
}

}  // namespace prvsly::nextstep
