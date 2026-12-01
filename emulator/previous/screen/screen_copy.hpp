/**
 * @file screen_copy.hpp
 * @brief The NeXT's display, copied from its video memory to an RGB565
 *        frame buffer, the lines that changed.
 *
 * The NeXT's display is 1120x832. The CPU board holds monochrome pixels as
 * 2 bits each or color pixels as 16 bits each, big endian. A NeXTdimension
 * holds 32 bits per pixel in blue, green, red, alpha order. The CPU boards
 * that are not Turbos and every NeXTdimension have 32 hidden pixels after
 * each visible line. A copy converts only the lines that changed, which on
 * the mostly still desktop are few. It finds them by comparing each line
 * with what the last copy saw, or, where it is given the marks of the rows
 * stored into (`RowMarks`), by taking those marks without reading the lines
 * that have none.
 *
 * Knows nothing of Previous, so `screen_copy_test.cpp` tests it on the
 * host; `screen_calls.cpp` hands it Previous's video memory and keeps one
 * copy for the console's picture and one for the cube's own display beside
 * a NeXTdimension's.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_SCREEN_SCREEN_COPY_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_SCREEN_SCREEN_COPY_HPP_

#include "core/memory/heap_array.hpp"
#include "core/picture/pixel_lines.hpp"
#include "core/picture/row_marks.hpp"
#include "emulator/previous/screen/next_screen.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly {

/// The NeXT's display's width, in pixels: `PRVSLY_NEXT_SCREEN_WIDTH`, `1120`.
/// Each line converted is this wide, and a frame buffer's pitch has to be at
/// least this.
inline constexpr std::size_t kNextScreenWidth = PRVSLY_NEXT_SCREEN_WIDTH;
/// Its height: `PRVSLY_NEXT_SCREEN_HEIGHT`, `832` lines, each compared and
/// converted on its own, and the lines a frame buffer has to hold.
inline constexpr std::size_t kNextScreenHeight = PRVSLY_NEXT_SCREEN_HEIGHT;
/// The pixels more on each line of a machine that isn't a Turbo and of a
/// NeXTdimension, which are not shown: `32`, so their lines are 1152 pixels
/// apart in video memory.
inline constexpr std::size_t kUnshownPixels = 32;
/// Bytes a NeXTdimension pixel takes: blue, green, red and unused alpha, `4`,
/// as `av::BgraToRgb565()` reads them.
inline constexpr std::size_t kDimensionBytesPerPixel = av::kBgraBytesPerPixel;
/// The bytes from one line of a NeXTdimension's video memory to the next:
/// `4608`, the shown pixels and `kUnshownPixels` more. The marks on its rows
/// count rows in these (`dimension_rows.hpp`).
inline constexpr std::size_t kDimensionLineBytes = (kNextScreenWidth + kUnshownPixels) * kDimensionBytesPerPixel;
/// The marks on the rows of the NeXT's display: one for each of its
/// `kNextScreenHeight` lines.
using ScreenRowMarks = RowMarks<kNextScreenHeight>;

/** @brief How the NeXT's video memory holds its display. */
struct VideoFormat {
  /// `true` for colour, 16 bits a pixel; `false`, the default, for
  /// monochrome, 2 bits a pixel. `screen_calls.cpp` passes Previous's
  /// `bColor`.
  bool color = false;
  /// `true` for a Turbo, whose lines have no pixels that aren't shown;
  /// `false`, the default, for the others, whose lines have 32 more.
  /// `screen_calls.cpp` passes Previous's `bTurbo`.
  bool turbo = false;
  /// `true` for a NeXTdimension's 32-bit BGRA pixels, with blue, green, red
  /// and an unused alpha byte in that order; `false` for the CPU board.
  bool dimension = false;
};

/** @brief Copies the NeXT's display to a frame buffer. */
class ScreenCopy {
public:
  /**
   * @brief Gives it the frame buffer, and copies everything next time.
   * @param pixels The frame buffer, RGB565; it holds `kNextScreenHeight`
   *        lines of @p pitch pixels each, or the copies leave it alone.
   *        Empty leaves the copies without one.
   * @param pitch The pixels from one line's start to the next's, at least
   *        `kNextScreenWidth`, or the copies leave the frame buffer alone.
   */
  void Attach(std::span<std::uint16_t> pixels, std::size_t pitch);

  /**
   * @brief Copies the lines of the display that changed since the last copy.
   *
   * Without @p stored, the first copy sets aside room for every line's
   * bytes in the largest format, 4480 bytes a line for a NeXTdimension, and
   * copies nothing while that room can't be had. A format other than the
   * last one's copies every line, as @p force does, and so does a copy with
   * @p stored after one without, or the other way round.
   *
   * @param video The NeXT's video memory, from its first line; empty while
   *        the NeXT shows nothing, which blanks the frame buffer once.
   *        Shorter than the display in @p format, it is left alone and
   *        nothing is copied.
   * @param format How it holds the display.
   * @param force `true` copies every line, and blanks again while it shows
   *        nothing; `false` copies only the lines that changed and those
   *        `RedrawRows()` asked for.
   * @param stored The marks of the rows stored into since the last copy, or
   *        `nullptr`, the default. Given, each line's mark is taken before
   *        the line is read, and a line without one counts as unchanged
   *        without being compared; `screen_calls.cpp` gives the
   *        NeXTdimension's (`DimensionRows()` in `dimension_rows.hpp`).
   *        `nullptr` compares each line with what the last copy saw.
   * @return `true` if anything was copied or blanked; `false` if not, and
   *         without a frame buffer.
   */
  bool Copy(std::span<const std::uint8_t> video, VideoFormat format, bool force, ScreenRowMarks *stored = nullptr);

  /** @brief Copies everything next time: the machine changed or was reset. */
  void Invalidate();

  /**
   * @brief Copies the lines something drew over next time, changed or not.
   *
   * The next copy of the display's lines copies them and forgets them, and a
   * second call before it replaces the first.
   *
   * @param first The first, from the top, any; one past the last line asks
   *        for none.
   * @param count How many from it, any; `0` none, and those past the last
   *        line are left out.
   */
  void RedrawRows(std::size_t first, std::size_t count);

private:
  /**
   * @brief Converts one line of the display into the frame buffer.
   * @param line The line in video memory, what is shown of it: 4480 bytes in
   *        a NeXTdimension, 2240 in colour, 280 in monochrome.
   * @param format How the line holds its pixels.
   * @param out The frame buffer's line, `kNextScreenWidth` pixels.
   */
  static void Convert(std::span<const std::uint8_t> line, const VideoFormat &format, std::span<std::uint16_t> out);

  /**
   * @brief Whether a line changed since the last copy, by its mark or by
   *        comparing it; afterwards it counts as seen.
   * @param row The line, from `0` to `kNextScreenHeight - 1`.
   * @param line Its shown bytes in video memory.
   * @param stored The marks of the rows stored into, whose mark for @p row
   *        this takes, or `nullptr` to compare @p line with what the last
   *        copy saw and keep it for the next.
   * @return `true` if it is marked, or differs from what the last copy saw;
   *         `false` if not.
   */
  bool Changed(std::size_t row, std::span<const std::uint8_t> line, ScreenRowMarks *stored);

  /** @brief Writes black over the whole frame buffer. */
  void Blank();

  /// The frame buffer, `kNextScreenHeight` lines of `m_nPitch`; empty at the
  /// start and when `Attach()` was given none.
  std::span<std::uint16_t> m_Pixels;
  /// Its pixels from line to line, from `kNextScreenWidth` up for a frame
  /// buffer that is copied to; `0` at the start.
  std::size_t m_nPitch = 0;
  /// What the last copy saw of each line, `kNextScreenHeight` lines of the
  /// shown bytes; empty until the first copy without marks sets it aside,
  /// and not kept by a copy with them.
  HeapArray<std::uint8_t> m_Seen;
  /// The format of the last copy; monochrome and not a Turbo at the start.
  VideoFormat m_Format;
  /// Whether the last copy took marks of the rows stored into, so `m_Seen`
  /// was not kept: `true` if it did, `false` at the start and if it
  /// compared.
  bool m_bMarked = false;
  /// Whether `m_Seen` and the frame buffer hold the last copy, so a line
  /// that is the same is left out; `false` at the start, after `Attach()`,
  /// `Invalidate()`, a blank, a change of format and a change of
  /// `m_bMarked`, `true` after a copy.
  bool m_bValid = false;
  /// The first of the lines copied next time, changed or not, from the top;
  /// `0` at the start and after each copy of the display's lines.
  std::size_t m_nRedrawFirst = 0;
  /// How many lines from it; `0`, none, at the start and after each copy of
  /// the display's lines.
  std::size_t m_nRedrawCount = 0;
};

}  // namespace prvsly

#endif  // PRVSLY_EMULATOR_PREVIOUS_SCREEN_SCREEN_COPY_HPP_
