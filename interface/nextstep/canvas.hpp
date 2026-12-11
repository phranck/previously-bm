/**
 * @file canvas.hpp
 * @brief An RGB565 picture the menu is drawn into, and the places and
 *        rectangles drawn in it.
 *
 * Every part of `interface/nextstep/` draws through a `Canvas`, which keeps
 * each write inside the picture: a pixel outside it is left out, so a part
 * reaching past an edge is cut there. The colors are the kit's
 * (`prvsly_kit_tokens.hpp`, `scripts/build/kit_tokens.py`), turned into
 * RGB565 by `Color565()`. Knows nothing of a board, so `nextstep_test.cpp`
 * tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_CANVAS_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_CANVAS_HPP_

#include "core/picture/rgb565.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::nextstep {

/// The bits of each of a kit color's three channels: `8`.
inline constexpr unsigned kChannelBits = 8;
/// Where green starts in a kit color, `0xRRGGBB`: bit `8`.
inline constexpr unsigned kGreenShift = kChannelBits;
/// Where red starts: bit `16`.
inline constexpr unsigned kRedShift = kGreenShift + kChannelBits;
/// One channel of a kit color, in its low bits: `0xFF`.
inline constexpr std::uint32_t kChannelMask = 0xFFU;
/// The parts a room is split into to center something in it: `2`, one on
/// each side, and the sides a frame or an inset lies on across or down.
inline constexpr int kSides = 2;
/// A pixel covered whole by what is blended onto it: `255`, which sets it
/// to that color; `0` leaves it, and every value between mixes the two.
inline constexpr std::uint8_t kFullCoverage = 0xFF;

/**
 * @brief The RGB565 pixel of one of the kit's colors.
 * @param rgb The color as the kit writes it, `0xRRGGBB`; the bits above are
 *        left out.
 * @return The pixel, as `av::Rgb565FromRgb()` packs it.
 */
[[nodiscard]] constexpr std::uint16_t Color565(std::uint32_t rgb) {
  return av::Rgb565FromRgb(static_cast<std::uint8_t>((rgb >> kRedShift) & kChannelMask),
                           static_cast<std::uint8_t>((rgb >> kGreenShift) & kChannelMask),
                           static_cast<std::uint8_t>(rgb & kChannelMask));
}

/** @brief A pixel's place in a canvas. */
struct Point {
  int column = 0;  ///< Its column, from the left, any; `0` by default. Outside the canvas, nothing is drawn.
  int row = 0;     ///< Its row, from the top, any; `0` by default. Likewise.
};

/** @brief A rectangle of a canvas's pixels. */
struct Rect {
  int left = 0;    ///< Its left column, any; `0` by default.
  int top = 0;     ///< Its top row, any; `0` by default.
  int width = 0;   ///< Its columns; `0`, the default, or fewer is empty.
  int height = 0;  ///< Its rows; `0`, the default, or fewer is empty.
};

/** @brief A color laid over part of a pixel, as a smoothed edge is. */
struct Ink {
  /// The color, RGB565; `0`, black, by default.
  std::uint16_t color = 0;
  /// How much of the pixel it covers: `0`, the default, leaves the pixel,
  /// `kFullCoverage` sets it to `color`, and a value between mixes each
  /// channel in that share.
  std::uint8_t coverage = 0;
};

/** @brief How a canvas's pixels lie in its buffer. */
struct CanvasShape {
  int width = 0;   ///< The columns drawn into, from `1` up; `0` by default.
  int height = 0;  ///< The rows, from `1` up; `0` by default.
  int pitch = 0;   ///< Pixels from one row to the next, at least `width`; `0` by default.
};

/** @brief An RGB565 picture to draw into, every write kept inside it. */
class Canvas {
public:
  /**
   * @brief A canvas over a buffer's pixels.
   * @param pixels The pixels, row after row: `pitch` for each row but the
   *        last, and `width` for the last, at least.
   * @param shape The size drawn into and the pitch. A shape that the
   *        pixels can't hold, or one with a side below `1` or a pitch below
   *        its width, makes an empty canvas, which draws nothing.
   */
  Canvas(std::span<std::uint16_t> pixels, CanvasShape shape);

  /**
   * @brief The columns from this canvas's `0` to the picture's right edge.
   * @return From `1` up; `0` for an empty canvas and for one whose `0` lies
   *         at or past that edge.
   */
  [[nodiscard]] int Width() const { return m_Shape.width > m_Origin.column ? m_Shape.width - m_Origin.column : 0; }

  /**
   * @brief The rows from this canvas's `0` to the picture's bottom edge.
   * @return From `1` up; `0` for an empty canvas and for one whose `0` lies
   *         at or below that edge.
   */
  [[nodiscard]] int Height() const { return m_Shape.height > m_Origin.row ? m_Shape.height - m_Origin.row : 0; }

  /**
   * @brief Sets one pixel.
   * @param point Where; outside the canvas, nothing is drawn.
   * @param color The pixel, RGB565.
   */
  void Set(Point point, std::uint16_t color);

  /**
   * @brief Mixes a color into one pixel by how much of the pixel it covers,
   *        as a smoothed glyph's edge is drawn.
   * @param point Where; outside the canvas, nothing is drawn.
   * @param ink The color and its coverage.
   */
  void Blend(Point point, Ink ink);

  /**
   * @brief Fills a rectangle.
   * @param rect The rectangle; the part outside the canvas is left out.
   * @param color The pixel, RGB565.
   */
  void Fill(const Rect &rect, std::uint16_t color);

  /**
   * @brief The same picture, its writes kept inside a rectangle as well, as a
   *        text field keeps its words and a list its rows.
   * @param clip The rectangle, in this canvas's columns and rows, any; only
   *        its part inside what this canvas already draws into counts.
   * @return A canvas over the same pixels and in the same columns and rows,
   *         which draws nothing outside either.
   */
  [[nodiscard]] Canvas Clipped(const Rect &clip) const;

  /**
   * @brief The same picture seen from another corner, as the Control Board draws a
   *        question laid out in its mockup's picture into a larger one, or a
   *        panel moved away from where its layout puts it.
   * @param corner Where the new canvas's `0`, `0` lies in this one, any: a
   *        corner left of, above or past this one's picture moves everything
   *        drawn by as much.
   * @return A canvas over the same pixels whose column and row `0` are this
   *         one's @p corner, which draws only where this one does.
   */
  [[nodiscard]] Canvas Shifted(Point corner) const;

private:
  /**
   * @brief Whether a pixel lies where this canvas draws.
   * @param point The pixel, in this canvas's columns and rows.
   * @return `true` inside the clip, which is never outside the picture.
   */
  [[nodiscard]] bool Inside(Point point) const;

  /**
   * @brief Where a pixel lies in the buffer.
   * @param point The pixel, in this canvas's columns and rows, inside the clip.
   * @return Its index in `m_Pixels`.
   */
  [[nodiscard]] std::size_t IndexOf(Point point) const;

  std::span<std::uint16_t> m_Pixels{};  ///< The buffer; empty for an empty canvas.
  CanvasShape m_Shape;                ///< The buffer's picture; all `0` for an empty canvas.
  /// Where this canvas's column and row `0` lie in the buffer's picture, any;
  /// its `0`, `0` until `Shifted()` moves it.
  Point m_Origin{};
  /// Where it draws, in its own columns and rows: the whole picture unless
  /// `Clipped()` narrowed it, and never outside the picture.
  Rect m_Clip;
};

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_CANVAS_HPP_
