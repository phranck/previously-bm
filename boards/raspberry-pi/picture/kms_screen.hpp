/**
 * @file kms_screen.hpp
 * @brief The picture on the kernel's own display driver.
 *
 * The direct display driver (`boards/raspberry-pi/display/`, `docs/raspberry-pi-4.md`,
 * `docs/raspberry-pi-5.md`) shows the picture through the HVS, the Pi's hardware
 * scaler, in two buffers of its own. The HVS gets the view as it is, and
 * only the lines that changed are drawn again (`frame_shadow.hpp`). With
 * the `Kms` driver it also sets the display's mode, the one the resolution
 * setting asks for, at the frame rate the emulator asks for.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_KMS_SCREEN_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_KMS_SCREEN_HPP_

#include "core/picture/frame_shadow.hpp"
#include "core/picture/source_picture.hpp"
#include "boards/raspberry-pi/display/board/display.hpp"

#include <cstdint>
#include <optional>
#include <span>

namespace av {

/** @brief What switching the mode to a frame rate did. */
struct RateMatch {
  /// `true` if the mode changed, or a failed change was undone, which
  /// `prvsly_display_match_rate()` answers as `1`; `false`, the default, if
  /// it stayed.
  bool changed = false;
  /// `true` if its size changed, and `Pi4Video` lays the picture out again
  /// before the next frame; `false` by default.
  bool resized = false;
};

/**
 * @brief The picture on the direct display driver.
 *
 * `Pi4Video` makes one with the `Hvs` or `Kms` driver and drops it if it
 * can't attach or show the picture (`video_output.cpp`).
 */
class KmsScreen {
public:
  /**
   * @brief Takes over the HDMI port from the firmware.
   * @param framebuffer The firmware's framebuffer, for a board that carves
   *        its buffers out of it: the Pi 5 does where its HVS reads the
   *        ARM's memory only through the framebuffer
   *        (`boards/raspberry-pi/display/pi5/display_driver.cpp`).
   * @param pitch_bytes Its bytes a line.
   * @param only The HDMI port to take, `0` or `1`, as a display plugged into
   *        it asks for; `std::nullopt`, the default, for the board's choice
   *        at start up (`kms::DisplayCore::Attach()`).
   * @param request The mode a port the kernel starts itself runs, where no
   *        firmware mode runs on it; `kms::kStartingRequest` by default.
   * @return `false` if the driver can't; the firmware's framebuffer stays.
   */
  bool Attach(std::span<std::uint32_t> framebuffer, unsigned pitch_bytes,
              std::optional<unsigned> only = std::nullopt, const kms::ModeRequest &request = kms::kStartingRequest);

  /**
   * @brief The mode's size.
   * @return Its pixels: the mode the firmware left, or the last one
   *         `MatchRate()` set.
   */
  [[nodiscard]] kms::Size Size() const { return {.width = m_Display.Width(), .height = m_Display.Height()}; }

  /**
   * @brief The HDMI port the picture is shown on.
   * @return `0` for HDMI0 or `1` for HDMI1, the port `Attach()` took.
   */
  [[nodiscard]] unsigned Port() const { return m_Display.Port(); }

  /**
   * @brief Shows each frame as a layout says, drawn whole next.
   * @param layout The picture's size and where and how it is shown.
   * @return `false` if the HVS can't show it so, and `Pi4Video` then falls
   *         back to the framebuffer.
   */
  bool ShowPicture(const kms::PictureLayout &layout);

  /**
   * @brief Whether the buffer on the screen shows the view as it is now.
   * @param source The emulator's picture.
   * @return `true` if nothing needs drawing for it; `false` after
   *         `ShowPicture()` and `Blank()`, which forget what was drawn.
   */
  bool ShowsView(const SourcePicture &source);

  /**
   * @brief Whether a frame can be drawn now without waiting for the screen.
   *
   * The buffer drawn next stays on the screen until the HVS starts the
   * frame after the last flip, and `PresentView()` waits for that. The
   * front end shows its frames only once this answers `true`
   * (`Pi4Video::FrameReady()`), so the emulator's core never spends the
   * rest of a refresh waiting for it.
   *
   * @return `true` once the buffer is off the screen, and without a
   *         picture; `false` while it is still shown.
   */
  [[nodiscard]] bool CanPresent() const { return m_Display.BackBufferFree(); }

  /**
   * @brief Draws the view's changed lines into the next buffer and shows it
   *        from the next refresh on, without waiting for that refresh.
   *
   * Does nothing while the driver gives no buffer to draw into.
   *
   * @param source The emulator's picture.
   */
  void PresentView(const SourcePicture &source);

  /**
   * @brief The HVS channel's frame count, which moves on at each refresh.
   * @return From `0` to `hvs::FrameCountMask`.
   */
  [[nodiscard]] unsigned FrameCount() const { return m_Display.FrameCount(); }

  /**
   * @brief Waits until a frame handed over at a frame count has had its
   *        refresh, up to 100 ms; asked while no worker shows a frame.
   * @param from `FrameCount()` as the frame was handed over.
   * @return `true` once it had its refresh; `false` on a time out.
   */
  bool WaitForRefresh(unsigned from) const { return m_Display.WaitForRefresh(from); }

  /**
   * @brief Switches to the video mode a request asks for, if it can.
   * @param request The frame rate, the sound's sample rate and the lines of
   *        the size asked for, `0` for the display's preferred mode.
   * @return What it did.
   */
  RateMatch MatchRate(const kms::ModeRequest &request);

  /** @brief Shows a black screen, before halting, and forgets what was drawn. */
  void Blank();

  /**
   * @brief The flips since the last call, by the refreshes since the flip
   *        before each, which starts the count anew.
   * @return The sums (`kms::Frames::TakeFlipCounts()`).
   */
  prvsly::FlipCounts TakeFlipCounts() { return m_Display.TakeFlipCounts(); }

  /** @brief Gives the screen back to the firmware. */
  void Release() { m_Display.Release(); }

  /**
   * @brief Whether a second screen may show a picture on the other HDMI
   *        output beside this one's (`kms::Display::CanShowSecond()`).
   * @return `true` on a Pi 4, and on a Pi 5 whose pictures go in memory once
   *         attached; `false` otherwise.
   */
  [[nodiscard]] bool CanShowSecond() const { return m_Display.CanShowSecond(); }

  /**
   * @brief Pairs it with the screen on the other HDMI output, so each keeps
   *        the HVS memory it uses clear of the other's
   *        (`kms::DisplayCore::PairHvs()`).
   *
   * Called before the other attaches.
   *
   * @param other The other screen, not this one; it outlives the pairing or
   *        unpairs as it goes.
   */
  void PairWith(KmsScreen &other) { m_Display.PairHvs(other.m_Display); }

private:
  kms::Display m_Display;        ///< The board's driver.
  /// What each buffer was last given of the view; nothing at the start.
  FrameShadow m_Shadow;
};

}  // namespace av

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_KMS_SCREEN_HPP_
