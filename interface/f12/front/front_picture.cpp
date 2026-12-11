/**
 * @file front_picture.cpp
 * @brief The picture the Control Board and its messages show: see
 *        `front_picture.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/front/front_picture.hpp"

#include "host/input.h"
#include "host/log.h"
#include "host/picture.h"
#include "interface/f12/menu_layout.hpp"
#include "interface/nextstep/canvas.hpp"

#include "prvsly_kit_tokens.hpp"

#include <cstddef>

namespace prvsly::f12 {

namespace {

/// The pixels kept for the picture: as many as its largest area,
/// `kAreaWidthMax` by `kAreaHeightMax`, holds.
constexpr std::size_t kPicturePixels = static_cast<std::size_t>(kAreaWidthMax) * kAreaHeightMax;
/// `prvsly_picture_show()`'s wait for the display's next refresh: `1`.
constexpr int kWaitForRefresh = 1;
/// The left mouse button's bit in what `prvsly_mouse_read()` gives: bit `0`.
constexpr unsigned kLeftButton = 0x01U;

/// The front end's picture.
FrontPicture s_Picture;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one picture, see front_picture.hpp

}  // namespace

std::span<std::uint16_t> FrontPicture::Pixels() {
  if (m_Pixels.Empty() && !m_Pixels.Allocate(kPicturePixels)) {
    prvsly_log("Control Board: no memory for its picture");
  }
  return m_Pixels.Span();
}

nextstep::Canvas FrontPicture::Canvas() {
  const std::span<std::uint16_t> pixels = Pixels();
  if (pixels.empty()) {
    return {pixels, {}};
  }
  int width = 0;
  int height = 0;
  prvsly_display_size(&width, &height);
  const MenuSize area = MenuArea({.width = width, .height = height});
  if (area.width != m_Area.width || area.height != m_Area.height) {
    m_Area = area;
    m_Pointer.SetArea(area);
    // The display changed size while the picture shows, as after another
    // resolution: it is shown again at its new size.
    if (m_bShown) {
      Replace();
    }
  }
  return {pixels.first(static_cast<std::size_t>(area.width) * static_cast<std::size_t>(area.height)),
          {.width = area.width, .height = area.height, .pitch = area.width}};
}

void FrontPicture::Replace() {
  // The desk's purple round the picture, so the screen shows no black beside it.
  prvsly_picture_replace(Pixels().data(), m_Area.width, m_Area.height, nextstep::Color565(kit::kDesktop));
}

void FrontPicture::Show() {
  if (Pixels().empty()) {
    return;
  }
  // What the mouse did before was the NeXT's or the other picture's: its
  // movement is dropped, and a button held clicks only once let go.
  int right = 0;
  int down = 0;
  int buttons = 0;
  m_Button.Reset(prvsly_mouse_read(&right, &down, &buttons) != 0 && (static_cast<unsigned>(buttons) & kLeftButton) != 0);
  Replace();
  m_bShown = true;
}

void FrontPicture::Hide() {
  prvsly_picture_replace(nullptr, 0, 0, 0);
  m_bShown = false;
}

void FrontPicture::DrawPointer() { m_Pointer.Draw(AreaPixels()); }

std::span<std::uint16_t> FrontPicture::AreaPixels() {
  const std::span<std::uint16_t> pixels = Pixels();
  return pixels.empty() ? pixels : pixels.first(static_cast<std::size_t>(m_Area.width) * static_cast<std::size_t>(m_Area.height));
}

MouseStep FrontPicture::TakeMouse() {
  int right = 0;
  int down = 0;
  int buttons = 0;
  if (prvsly_mouse_read(&right, &down, &buttons) == 0) {
    return {};
  }
  const bool moved = right != 0 || down != 0;
  if (moved) {
    const std::span<std::uint16_t> pixels = AreaPixels();
    m_Pointer.Erase(pixels);
    m_Pointer.MoveBy(right, down);
    m_Pointer.Draw(pixels);
  }
  return {.step = m_Button.Take((static_cast<unsigned>(buttons) & kLeftButton) != 0, moved), .tip = m_Pointer.Tip()};
}

std::optional<nextstep::Point> FrontPicture::TakeClick() {
  const MouseStep mouse = TakeMouse();
  if (mouse.step != ButtonStep::Pressed) {
    return std::nullopt;
  }
  return mouse.tip;
}

void FrontPicture::Present() { prvsly_picture_show(kWaitForRefresh); }

FrontPicture &ThePicture() { return s_Picture; }

}  // namespace prvsly::f12
