/**
 * @file sim_picture.hpp
 * @brief The desktop simulator's picture: the emulator's frame buffer, the
 *        part of it shown, a picture in place of it, and a screenshot of what
 *        is shown.
 *
 * There is no window: a script saves what a display would show as a PPM
 * file, the same bytes the Pi's test endpoint sends for the same screen
 * (`core/screenshot/screenshot.h`), and the live page reads the same
 * (`LiveServer` in `boards/desktop/live/live_server.hpp`).
 *
 * Only the emulator's thread uses it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_DESKTOP_PICTURE_SIM_PICTURE_HPP_
#define PRVSLY_BOARDS_DESKTOP_PICTURE_SIM_PICTURE_HPP_

#include "core/memory/heap_array.hpp"
#include "core/screenshot/screenshot.h"

#include <cstdint>
#include <span>

namespace prvsly::desktop {

/**
 * @brief The part of the frame buffer that is shown.
 *
 * The emulator sets it through `prvsly_picture_view()`: the NeXT's whole
 * screen, at `0`, `0`, `1120` by `832`, or the menu's area, at `0`, `0`,
 * `640` by `460`. Every field is `0` by default, which shows nothing.
 */
struct PictureView {
  /// Its left column, from `0`; `0` by default. A screenshot with a
  /// negative one fails, and the live page shows nothing.
  int left = 0;
  /// Its top row, from `0`; `0` by default, as for `left`.
  int top = 0;
  /// Its columns, more than `0` to show anything, at most `8192` for a
  /// screenshot (`PRVSLY_PPM_SIDE_MAX`); `0` by default.
  int width = 0;
  /// Its rows, as for `width`; `0` by default.
  int height = 0;
};

/**
 * @brief The frame buffer, and the part of it shown.
 *
 * The simulator holds one (`Simulator::Picture()`); the emulator reaches it
 * through `prvsly_picture_open()`, `prvsly_picture_view()` and
 * `prvsly_picture_replace()`, a script's
 * `shot` line through `Simulator::Screenshot`, and the live page through
 * `LiveServer`.
 */
class SimPicture {
public:
  /**
   * @brief Allocates a black frame buffer, its rows without a gap between them.
   *
   * The emulator asks once, as it starts, for the NeXT's `1120` by `832`
   * (`prvsly_picture_open()`).
   *
   * @param width Its pixels a row, more than `0`.
   * @param height Its rows, more than `0`.
   * @return `true` once the buffer is there; `false` if there isn't the
   *         memory or a side isn't more than `0`, and `prvsly_picture_open()`
   *         then answers `1`.
   */
  bool Open(int width, int height);

  /**
   * @brief The frame buffer, RGB565 as `core/picture/rgb565.h` lays it out.
   * @return Its pixels, width times height of them, row by row; empty before
   *         `Open()`. The emulator draws into them.
   */
  [[nodiscard]] std::span<std::uint16_t> Pixels() const { return m_Pixels.Span(); }

  /**
   * @brief The pixels from one row's start to the next's.
   * @return The frame buffer's width, as there is no gap between rows; `0`
   *         before `Open()`. `prvsly_picture_open()` gives the emulator twice
   *         it, in bytes.
   */
  [[nodiscard]] int Pitch() const { return m_nWidth; }

  /**
   * @brief Sets the part of the frame buffer that is shown.
   *
   * Nothing is checked here: a screenshot and `Shown()` check the part
   * against the frame buffer. While a picture is shown in place of it, the
   * part is kept for when it goes.
   *
   * @param view The part, any.
   */
  void SetView(const PictureView &view) { m_View = view; }

  /**
   * @brief Shows a picture in place of the emulator's, or the emulator's
   *        again.
   *
   * `prvsly_picture_replace()` passes it on. The pixels are read where they
   * are, at every screenshot and every frame of the live page, until the
   * next call. Both show the picture alone, without its border color.
   *
   * @param replacement The picture; a zeroed one, one without pixels, or one
   *        with a side outside `1` to `PRVSLY_REPLACEMENT_SIDE_MAX` shows the
   *        emulator's again.
   */
  void SetReplacement(const prvsly_replacement &replacement) { m_Replacement = replacement; }

  /**
   * @brief What a display would show (`prvsly_screen_shown()`).
   * @return The picture in place of the emulator's while there is one, else
   *         the frame buffer, its size and the part last set; the frame
   *         buffer is `nullptr` and its sides `0` before `Open()`.
   */
  [[nodiscard]] prvsly_screen Screen() const;

  /**
   * @brief What a display would show, for the live page, which reads its
   *        rows from the first pixel on, `Screen().pitch` apart.
   * @return The first pixel of `Screen()`'s area; `nullptr` unless the whole
   *         area lies in its picture (`prvsly_screenshot_area_fits()`).
   */
  [[nodiscard]] const std::uint16_t *Shown() const;

  /**
   * @brief The part of the frame buffer that is shown.
   * @return The part last set, and all `0` before the first.
   */
  [[nodiscard]] const PictureView &View() const { return m_View; }

  /**
   * @brief Writes what a display would show (`Screen()`) to a file as a
   *        binary PPM.
   *
   * The bytes are those `prvsly_screenshot_ppm()` makes, as a Pi's test build
   * sends them. A script's `shot` line asks for it, and the simulator
   * reports `"saved "` or `"could not save "` with the path.
   *
   * @param path The file's path, any; a file there is replaced.
   * @return `true` once the file is written; `false` if nothing is shown, a
   *         side is above `PRVSLY_PPM_SIDE_MAX`, the part shown lies outside
   *         the frame buffer, there isn't the memory, or the file can't be
   *         written.
   */
  [[nodiscard]] bool SaveScreenshot(const char *path) const;

private:
  /// The frame buffer, width times height pixels; none at the start.
  HeapArray<std::uint16_t> m_Pixels;
  /// Its pixels a row, more than `0` once open; `0` at the start.
  int m_nWidth = 0;
  /// Its rows, more than `0` once open; `0` at the start.
  int m_nHeight = 0;
  /// The part shown; all `0`, nothing, at the start.
  PictureView m_View;
  /// The picture in place of the emulator's; none, all zeroed, at the start.
  prvsly_replacement m_Replacement{};
};

}  // namespace prvsly::desktop

#endif  // PRVSLY_BOARDS_DESKTOP_PICTURE_SIM_PICTURE_HPP_
