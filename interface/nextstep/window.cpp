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

namespace prvsly::nextstep {

namespace {

/// From the frame's outer edge to the bar's face: the frame line and the lit line.
constexpr int kBarInset = kit::kFrameLine + kit::kTitleLedge;
/// From the bar's edge to the title's room: the inset, a button and the gap.
constexpr int kTitleRoomInset = kit::kTitleInset + kit::kWindowButton + kit::kTitleGap;
/// How much an attention panel's shadow darkens what it falls on: 35
/// percent black, the shadow's `rgba(0,0,0,.35)`, as a share of
/// `kFullCoverage`, rounded.
constexpr std::uint8_t kAskShadowCoverage = 89;

/// The rows of the bar's shadow that take its shadow color, the rest being
/// black: one of the two, as the kit's `--bar-foot` halves `--title-shadow`.
constexpr int kShadowColorRows = kit::kTitleShadow / 2;

/** @brief A title bar's colors in one state, `0xRRGGBB` each. */
struct BarColors {
  std::uint32_t light = kit::kTitleKeyLight;    ///< The lit line along its top and down its left; the key window's by default.
  std::uint32_t face = kit::kTitleKeyFace;      ///< Its face; the key window's by default.
  std::uint32_t shadow = kit::kTitleKeyShadow;  ///< Its shadow row and its right end; the key window's by default.
  std::uint32_t text = kit::kTitleKeyText;      ///< Its title; the key window's by default.
};

/**
 * @brief A state's colors, the kit's `--title-key-*`, `--title-main-*` and
 *        `--title-ordinary-*`.
 * @param state Which bar.
 * @return Its colors.
 */
BarColors ColorsOf(WindowState state) {
  switch (state) {
    case WindowState::Key:
      break;
    case WindowState::Main:
      return {.light = kit::kTitleMainLight, .face = kit::kTitleMainFace, .shadow = kit::kTitleMainShadow, .text = kit::kTitleMainText};
    case WindowState::Ordinary:
      return {.light = kit::kTitleOrdinaryLight,
              .face = kit::kTitleOrdinaryFace,
              .shadow = kit::kTitleOrdinaryShadow,
              .text = kit::kTitleOrdinaryText};
  }
  return {};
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
 * @brief Draws the title in one bit, as NeXTSTEP does, centered in the room
 *        between the buttons.
 * @param canvas Where.
 * @param bar The bar.
 * @param title UTF-8.
 * @param color Its color, `0xRRGGBB`.
 */
void DrawTitle(Canvas &canvas, const Rect &bar, std::string_view title, std::uint32_t color) {
  const TextStyle style{.weight = Weight::Bold, .size = kit::kTextSize, .color = color, .rendering = Rendering::OneBit};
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
 * @brief Draws the title bar in a state's colors, as the kit's shared title
 *        bar rule does: inside the frame line, the lit line along its top row
 *        and down its left column, the face, the shadow row under it and up
 *        its right column from under the lit line, and a black row along its
 *        foot.
 * @param canvas Where.
 * @param frame The window or the panel the bar stands in.
 * @param colors The state's colors.
 * @return The bar's face and shadow (`TitleBarOf()`), for what stands on it.
 */
Rect DrawBar(Canvas &canvas, const Rect &frame, const BarColors &colors) {
  const Rect bar = TitleBarOf(frame);
  const Rect whole{.left = bar.left - kit::kTitleLedge,
                   .top = bar.top - kit::kTitleLedge,
                   .width = bar.width + (kSides * kit::kTitleLedge),
                   .height = kit::kTitleLedge + bar.height};
  const int lit_rows = kit::kTitleLedge + kit::kTitleBar + kShadowColorRows;
  canvas.Fill(whole, Color565(kit::kBlack));
  canvas.Fill({.left = bar.left, .top = bar.top, .width = bar.width + kit::kTitleLedge, .height = kit::kTitleBar + kShadowColorRows},
              Color565(colors.shadow));
  canvas.Fill({.left = bar.left, .top = bar.top, .width = bar.width, .height = kit::kTitleBar}, Color565(colors.face));
  canvas.Fill({.left = whole.left, .top = whole.top, .width = whole.width, .height = kit::kTitleLedge}, Color565(colors.light));
  canvas.Fill({.left = whole.left, .top = whole.top, .width = kit::kTitleLedge, .height = lit_rows}, Color565(colors.light));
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
  return DrawBar(canvas, frame, ColorsOf(WindowState::Key));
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
  const BarColors colors = ColorsOf(state);
  const Rect bar = DrawBar(canvas, frame, colors);
  DrawPicture(canvas, {.column = bar.left + kit::kTitleInset, .row = ButtonTop(bar)}, kit::kWbtnMini);
  DrawCloseButton(canvas, bar);
  DrawTitle(canvas, bar, title, colors.text);
}

void DrawAttentionPanel(Canvas &canvas, const Rect &frame) { DrawPanel(canvas, frame); }

void DrawNotificationPanel(Canvas &canvas, const Rect &frame) { DrawCloseButton(canvas, DrawPanel(canvas, frame)); }

}  // namespace prvsly::nextstep
