/**
 * @file notification_picture.cpp
 * @brief The notifications drawn into the NeXT's picture: see
 *        `notification_picture.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/notification_picture.hpp"

#include "core/memory/span_at.hpp"
#include "interface/f12/menu_layout.hpp"
#include "interface/f12/notification_layout.hpp"
#include "interface/nextstep/pictures.hpp"
#include "interface/nextstep/text.hpp"
#include "interface/nextstep/window.hpp"

#include "prvsly_kit_pictures.hpp"
#include "prvsly_kit_tokens.hpp"

#include <array>
#include <cstddef>
#include <string_view>

namespace prvsly::f12 {

namespace {

/// The signs a notification wears, by the kit's names for them in the mockup:
/// the information sign for the admin's address, the alert sign for a
/// missing disk, which is the kit's `admin/web/parts/sign-alert.png` the
/// mockup shows as well, and the stop sign for Previous's notices.
constexpr std::array<nextstep::NamedPicture, 3> kSigns{{{.name = "sign-info", .picture = &kit::kSignInfo},
                                                        {.name = "sign-alert", .picture = &kit::kSignAlert},
                                                        {.name = "stop", .picture = &kit::kStop}}};

/** @brief How far a notification stands from where the mockup's of its kind stands. */
struct Offset {
  float across = 0.0F;  ///< Pixels to the right, any; `0` by default.
  float down = 0.0F;    ///< Rows down, any; `0` by default.
};

/**
 * @brief A box of the mockup's notification where this one stands.
 * @param box The box.
 * @param offset How far this notification stands from the mockup's.
 * @return The box moved.
 */
Box Moved(const Box &box, Offset offset) {
  return {.left = box.left + offset.across, .top = box.top + offset.down, .width = box.width, .height = box.height};
}

/**
 * @brief Draws a notification's sign at the left of its words.
 * @param canvas Where.
 * @param layout The mockup's notification of its kind.
 * @param offset How far this one stands from it.
 */
void DrawSign(nextstep::Canvas &canvas, const NotificationLayout &layout, Offset offset) {
  const kit::Picture *sign = nextstep::PictureNamed(kSigns, layout.words.art);
  if (sign == nullptr) {
    return;
  }
  const nextstep::Rect box = Snapped(Moved(layout.sign, offset));
  nextstep::DrawPicture(canvas, {.column = box.left, .row = box.top}, *sign);
}

/**
 * @brief Draws a notification's headline and its message's lines.
 *
 * The headline stands on a line of the kit's height in the bold an attention
 * panel names itself in. The message's lines stand `MessageLinePitch()` rows
 * apart, each set as a line of the kit's height half the difference lower,
 * which puts its baseline where a line of the pitch's own height has it.
 *
 * @param canvas Where, clipped to the notification's frame.
 * @param notice The notification.
 * @param layout The mockup's notification of its kind.
 * @param offset How far this one stands from it.
 */
void DrawWords(nextstep::Canvas &canvas, const Notice &notice, const NotificationLayout &layout, Offset offset) {
  const nextstep::TextStyle bold{.weight = nextstep::Weight::Bold, .size = nextstep::kAttentionNameSize};
  const Box headline = Moved(layout.headline, offset);
  nextstep::DrawText(canvas,
                     {.column = headline.left, .row = nextstep::BaselineRow({.top = headline.top, .height = kit::kLine}, bold)},
                     notice.headline.View(), bold);
  std::array<std::string_view, kMessageLinesMax> lines{};
  const std::size_t count = std::min(MessageLines(notice, lines), lines.size());
  const nextstep::TextStyle plain{};
  const Box message = Moved(layout.message, offset);
  const float pitch = MessageLinePitch(notice.notice);
  const float lower = (pitch - static_cast<float>(kit::kLine)) / static_cast<float>(nextstep::kSides);
  for (std::size_t at = 0; at < count; ++at) {
    const float top = message.top + (static_cast<float>(at) * pitch) + lower;
    nextstep::DrawText(canvas, {.column = message.left, .row = nextstep::BaselineRow({.top = top, .height = kit::kLine}, plain)},
                       At(std::span{lines}, at), plain);
  }
}

}  // namespace

prvsly_rows DrawNotifications(nextstep::Canvas &canvas, std::span<const Notice> standing) {
  std::array<NotificationPlace, kNotificationsMax> places{};
  const std::size_t count = PlacesOf(standing, static_cast<float>(canvas.Width()), places);
  for (std::size_t at = 0; at < count; ++at) {
    const Notice &notice = At(standing, at);
    const NotificationLayout &layout = NotificationLayoutOf(notice.notice);
    const NotificationPlace &place = At(std::span{places}, at);
    const Offset offset{.across = place.frame.left - layout.frame.left, .down = place.frame.top - layout.frame.top};
    const nextstep::Rect frame = Snapped(place.frame);
    nextstep::DrawNotificationPanel(canvas, frame);
    // What a notification holds stays inside it, as `nx-notification`'s
    // `overflow: hidden` keeps it.
    nextstep::Canvas inside = canvas.Clipped(frame);
    DrawSign(inside, layout, offset);
    DrawWords(inside, notice, layout, offset);
  }
  return RowsCovered(std::span{places}.first(count), canvas.Height());
}

}  // namespace prvsly::f12
