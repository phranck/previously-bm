/**
 * @file second_notice.cpp
 * @brief The notice on the second display of a NeXT with one screen
 *        (`prvsly_front_draw_second_notice()` in
 *        `emulator/previous/machine/front_calls.h`): two white lines in the
 *        middle of a black picture, in the kit's face.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/front_calls.h"

#include "interface/nextstep/canvas.hpp"
#include "interface/nextstep/text.hpp"

#include "prvsly_kit_tokens.hpp"

#include <array>
#include <cstddef>
#include <span>
#include <string_view>

namespace {

namespace kit = prvsly::kit;
namespace nextstep = prvsly::nextstep;

/// The notice's size in pixels to the em of the NeXT's `1120` by `832`
/// picture: `24`, twice the kit's text, so the lines read from a distance
/// once the picture fills the display.
constexpr int kNoticeTextSize = 24;

/// The notice's lines from the top, each centered across: that the NeXT has
/// one display, then where its picture is.
constexpr std::array<std::string_view, 2> kNoticeLines{
    "This NeXT has one display.",
    "Please use the other HDMI port.",
};

}  // namespace

extern "C" void prvsly_front_draw_second_notice(uint16_t *pixels, int pitch, int width, int height) {
  if (pixels == nullptr || width < 1 || height < 1 || pitch < width) {
    return;
  }
  const std::span<std::uint16_t> buffer{pixels, static_cast<std::size_t>(pitch) * static_cast<std::size_t>(height)};
  nextstep::Canvas canvas{buffer, {.width = width, .height = height, .pitch = pitch}};
  canvas.Fill({.left = 0, .top = 0, .width = width, .height = height}, nextstep::Color565(kit::kBlack));
  const nextstep::TextStyle style{.size = kNoticeTextSize, .color = kit::kWhite};
  const int line = nextstep::NormalLineHeight(style);
  const int block = line * static_cast<int>(kNoticeLines.size());
  float top = static_cast<float>(height - block) / static_cast<float>(nextstep::kSides);
  for (const std::string_view text : kNoticeLines) {
    const float left = (static_cast<float>(width) - nextstep::TextWidth(text, style)) / static_cast<float>(nextstep::kSides);
    static_cast<void>(nextstep::DrawText(
        canvas, {.column = left, .row = nextstep::BaselineRow({.top = top, .height = line}, style)}, text, style));
    top += static_cast<float>(line);
  }
}
