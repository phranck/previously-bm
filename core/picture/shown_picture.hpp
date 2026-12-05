/**
 * @file shown_picture.hpp
 * @brief Where the kernel sends the NeXT's picture and in which mode, as the admin's state names it.
 *
 * The display code writes it on the emulator's core whenever it shows a frame
 * (`Pi4Video::Present()` on a Pi), and the admin reads it on core 0 for its
 * state and events (`MachineFacts::picture`). It fits one word, so a single
 * atomic carries it between the cores without a lock.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PICTURE_SHOWN_PICTURE_HPP_
#define PRVSLY_CORE_PICTURE_SHOWN_PICTURE_HPP_

#include <cstddef>
#include <cstdint>

namespace prvsly {

/// The port a picture in the firmware's framebuffer names: none, because the
/// firmware chooses the HDMI port it shows its framebuffer on.
inline constexpr std::uint8_t kFirmwarePort = 0xFF;

/// The alignment of a `ShownPicture`: `8` bytes, its whole size, so
/// `std::atomic<ShownPicture>` is a plain load and store on every core.
inline constexpr std::size_t kShownPictureAlignment = 8;

/**
 * @brief The picture the kernel sends to a display: its HDMI port and its
 *        mode's size, and where the cube's second display goes.
 *
 * Eight bytes, aligned to `kShownPictureAlignment`.
 */
struct alignas(kShownPictureAlignment) ShownPicture {
  /// The mode's pixels a line, from `1`; `0` by default and while no picture
  /// is sent anywhere.
  std::uint16_t width = 0;
  /// The mode's lines, from `1`; `0` by default and while no picture is sent
  /// anywhere.
  std::uint16_t height = 0;
  /// The HDMI port the kernel's display driver sends the picture to, `0` or
  /// `1`, or `kFirmwarePort` in the firmware's framebuffer; `kFirmwarePort` by
  /// default.
  std::uint8_t port = kFirmwarePort;
  /// Whether the picture goes to a display driver at all; `false` by default
  /// and while the Pi runs without a framebuffer and without the kernel's
  /// display driver, as after a start without a display.
  bool sent = false;
  /// The HDMI port the cube's second display is shown on, `0` or `1`, or
  /// `kFirmwarePort` while it is shown on none; `kFirmwarePort` by default.
  std::uint8_t second_port = kFirmwarePort;
  /// Whether the emulator has the cube's second display open, so it belongs
  /// on the plugged port the picture does not take (`PlanSecond()` in
  /// `core/watch/display_plan.hpp`); `false` by default and on every NeXT
  /// with one screen.
  bool second_open = false;
};

static_assert(sizeof(ShownPicture) == kShownPictureAlignment, "the picture fits one word");

}  // namespace prvsly

#endif  // PRVSLY_CORE_PICTURE_SHOWN_PICTURE_HPP_
