/**
 * @file second_screen.hpp
 * @brief The second display on the other HDMI output: the cube's own
 *        display beside a NeXTdimension's picture, or the notice that the
 *        NeXT has one display.
 *
 * NeXTSTEP 3.3 uses the cube's MegaPixel Display as a second screen beside
 * the NeXTdimension's once its Preferences switch it on, and every other
 * NeXT has one screen. The emulator fills a buffer this gives it
 * (`prvsly_picture_open_second()` in `host/picture.h`) with the cube's
 * display or the notice, and this shows the buffer on the HDMI output the
 * console's picture is not on, through the kernel's display driver on the
 * HVS, scaled as the console's picture is.
 *
 * Only a board whose HVS shows two outputs and keeps the pictures in memory
 * has one (`av::KmsScreen::CanShowSecond()`): the Pi 4, and the Pi 5 with
 * its pictures in memory. `Pi4Video` holds one, shows it while a display is plugged into the
 * other output, and paces the frames by the console's output alone: a frame
 * the second screen can't take without waiting is left for the next.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_SECOND_SCREEN_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_SECOND_SCREEN_HPP_

#include "boards/raspberry-pi/picture/kms_screen.hpp"
#include "core/memory/heap_array.hpp"
#include "core/picture/source_picture.hpp"

#include <cstdint>
#include <memory>
#include <optional>

namespace av {

/** @brief The second display on the other HDMI output. */
class SecondScreen {
public:
  /**
   * @brief Gives the emulator the buffer of the second display's picture;
   *        core 1, while no worker shows a frame.
   * @param width Its pixels a line, more than `0`: the NeXT's `1120`.
   * @param height Its lines, more than `0`: `832`.
   * @param pixels Where the buffer's address goes; it is black, its rows
   *        without a gap.
   * @param pitch Where its bytes a line go: @p width times `2`.
   * @return `true` once the buffer is there; `false` with a side of `0` or
   *         less, or without the memory, and @p pixels and @p pitch are then
   *         left as they were.
   */
  bool Open(int width, int height, std::uint16_t **pixels, int *pitch);

  /**
   * @brief Whether the emulator has the buffer (`Open()`).
   * @return `true` once `Open()` gave it; `false` before.
   */
  [[nodiscard]] bool Opened() const { return !m_Source.Empty(); }

  /**
   * @brief The HDMI output the second picture is shown on.
   * @return `0` for HDMI0 or `1` for HDMI1 while it is shown; `std::nullopt`
   *         while it is not.
   */
  [[nodiscard]] std::optional<unsigned> Port() const {
    return m_Kms ? std::optional<unsigned>{m_Kms->Port()} : std::nullopt;
  }

  /**
   * @brief Shows the second picture on an HDMI output; core 1, while no
   *        worker shows a frame.
   *
   * Any output shown before is given back first. The output's HVS is paired
   * with the console's before it is taken over, so neither picture's memory
   * overlaps the other's (`KmsScreen::PairWith()`). With a mode request the
   * output runs the mode it asks for, as the console's does (`MatchRate()`);
   * without one it keeps the mode it runs, or a port the kernel starts runs
   * `kms::kStartingRequest`. The log hears `"Second display on HDMI"` and the
   * port, or a warning that it can't be shown there.
   *
   * @param console The console's screen, on the other output; it outlives
   *        this one's picture or `Release()` comes first.
   * @param port The output, `0` for HDMI0 or `1` for HDMI1, not the
   *        console's.
   * @param request The mode the output runs: the console's last request with
   *        the `Kms` driver; `std::nullopt` with the `Hvs` driver.
   * @param scale The share of the screen the display fills, as the console's
   *        `scale` setting (`av::PlaceView()`).
   * @return `true` once it is shown; `false` if there is no buffer, the
   *         output can't be taken or the HVS can't show the picture.
   */
  bool Show(KmsScreen &console, unsigned port, const std::optional<kms::ModeRequest> &request, double scale);

  /**
   * @brief Places the second picture on its output again, as large as a
   *        scale allows; core 1 or the picture's worker, one at a time.
   *        Nothing while it isn't shown.
   * @param scale The share of the screen it fills.
   * @return `true` while it is shown; `false` if it isn't, or the HVS can't
   *         show it so, and the output is then given back.
   */
  bool LayOut(double scale);

  /**
   * @brief Runs its output in the mode a request asks for, as the console's
   *        output runs it, and places the display again for a new size;
   *        core 1, while no worker shows a frame. Nothing while it isn't
   *        shown.
   * @param request The console's request.
   * @param scale The share of the screen the display fills.
   */
  void MatchRate(const kms::ModeRequest &request, double scale);

  /**
   * @brief Draws the lines of the second picture that changed and shows them
   *        from the next refresh on, without waiting for it; the picture's
   *        worker, after the console's frame.
   *
   * Nothing while it isn't shown, while the screen shows the display as it
   * is, or while the buffer drawn next is still on the screen: the frame is
   * then drawn with the next.
   */
  void Present();

  /** @brief Shows a black screen, before halting, and forgets what was drawn.
   *         Nothing while it isn't shown. */
  void Blank();

  /** @brief Gives its output back to the firmware and forgets it; nothing
   *         while it isn't shown. */
  void Release();

private:
  /**
   * @brief The buffer as the screen shows it: the whole of it.
   * @return Its pixels, pitch and view.
   */
  [[nodiscard]] SourcePicture Source() const;

  /// The kernel's display driver on the output, while the second picture is
  /// shown; none at the start and once given back.
  std::unique_ptr<KmsScreen> m_Kms;
  /// The second display's picture as the emulator fills it, RGB565; none before
  /// `Open()`.
  prvsly::HeapArray<std::uint16_t> m_Source;
  unsigned m_nWidth = 0;         ///< Its pixels a line; `0` before `Open()`.
  unsigned m_nHeight = 0;        ///< Its lines; `0` before `Open()`.
};

}  // namespace av

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_SECOND_SCREEN_HPP_
