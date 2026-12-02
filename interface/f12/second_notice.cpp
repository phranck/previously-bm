/**
 * @file second_notice.cpp
 * @brief The notice on the second display of a NeXT with one screen
 *        (`prvsly_front_draw_second_notice()` in
 *        `emulator/previous/machine/front_calls.h`): one white line in the
 *        middle of a black picture, in the kit's face.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/front_calls.h"

#include "interface/nextstep/canvas.hpp"
#include "interface/nextstep/text.hpp"

#include "prvsly_kit_tokens.hpp"

#include <cstddef>
#include <span>
#include <string_view>

namespace {

namespace kit = prvsly::kit;
namespace nextstep = prvsly::nextstep;

/// The notice's size in pixels to the em of the NeXT's `1120` by `832`
/// picture: `24`, twice the kit's text, so the line reads from a distance
/// once the picture fills the display.
constexpr int kNoticeTextSize = 24;

}  // namespace

extern "C" void prvsly_front_draw_second_notice(uint16_t *pixels, int pitch, int width, int height) {
  if (pixels == nullptr || width < 1 || height < 1 || pitch < width) {
    return;
  }
  const std::span<std::uint16_t> buffer{pixels, static_cast<std::size_t>(pitch) * static_cast<std::size_t>(height)};
  nextstep::Canvas canvas{buffer, {.width = width, .height = height, .pitch = pitch}};
  canvas.Fill({.left = 0, .top = 0, .width = width, .height = height}, nextstep::Color565(kit::kBlack));
  const nextstep::TextStyle style{.size = kNoticeTextSize, .color = kit::kWhite};
  const std::string_view notice = PRVSLY_SECOND_NOTICE;
  const int line = nextstep::NormalLineHeight(style);
  const float top = static_cast<float>(height - line) / static_cast<float>(nextstep::kSides);
  const float left = (static_cast<float>(width) - nextstep::TextWidth(notice, style)) / static_cast<float>(nextstep::kSides);
  static_cast<void>(nextstep::DrawText(
      canvas, {.column = left, .row = nextstep::BaselineRow({.top = top, .height = line}, style)}, notice, style));
}
