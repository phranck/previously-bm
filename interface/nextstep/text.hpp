/**
 * @file text.hpp
 * @brief Text in the admin's face, TeX Gyre Heros, drawn smoothed or in one bit.
 *
 * The menu sets its text as the admin does (`design/kit/base.css`): TeX
 * Gyre Heros, Regular or Bold, at a size in pixels to the em, smoothed, and
 * a window's title in one bit, which the kit draws unsmoothed. The
 * faces are the admin's own files (`prvsly_kit_faces.hpp`,
 * `scripts/build/kit_faces.py`), rasterized by stb_truetype
 * (`third_party/stb/stb_truetype.h`), each glyph at its place to the
 * fraction of a pixel and with the face's kerning between pairs. Text is
 * UTF-8 (`core/text/utf8.hpp`).
 *
 * Only core 1 draws the menu, so the faces are set up on the first call,
 * without a lock.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_TEXT_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_TEXT_HPP_

#include "interface/nextstep/canvas.hpp"

#include "prvsly_kit_tokens.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::nextstep {

/** @brief The face's two weights the kit sets text in. */
enum class Weight {
  Regular,  ///< `texgyreheros-regular.otf`: names, entries, readings.
  Bold,     ///< `texgyreheros-bold.otf`: titles, menu headers, the current entry.
};

/** @brief How a glyph's edge is drawn. */
enum class Rendering {
  Smoothed,  ///< Each pixel takes the share of it the glyph covers, as the admin draws its text.
  OneBit,    ///< Each pixel takes the color where the glyph covers half of it or more, and nothing else, as NeXTSTEP draws a window's title.
};

/** @brief How text is set. */
struct TextStyle {
  /// Its weight; `Weight::Regular` by default.
  Weight weight = Weight::Regular;
  /// Its size in pixels to the em, as a CSS `font-size`, from `1` up;
  /// `kit::kTextSize`, `12`, by default. `0` or less draws nothing.
  int size = kit::kTextSize;
  /// Its color, `0xRRGGBB`; `kit::kBlack` by default.
  std::uint32_t color = kit::kBlack;
  /// How its glyphs' edges are drawn; `Rendering::Smoothed` by default.
  Rendering rendering = Rendering::Smoothed;
};

/** @brief Where a text's baseline begins. */
struct TextOrigin {
  /// Its column, any, to a fraction of a pixel, as a browser places a text
  /// it centers; `0` by default. A glyph whose place falls outside the
  /// canvas is left out.
  float column = 0.0F;
  /// The row its capitals stand on, as `BaselineRow()` gives it, any; `0` by
  /// default.
  int row = 0;
};

/** @brief A line of text as CSS lays it out. */
struct TextLine {
  /// Its top row, any, to a fraction: a line of `16` centered in `19` rows
  /// begins `1.5` rows down; `0` by default.
  float top = 0.0F;
  /// Its height in pixels, as CSS's `line-height`: `kit::kLine`, the
  /// default, for the kit's text, and `kit::kTitleBar` for a menu's title.
  int height = kit::kLine;
};

/**
 * @brief How wide a text is set.
 * @param text UTF-8; a malformed sequence is the face's glyph for U+FFFD.
 * @param style How it is set.
 * @return Its advance in pixels, to a fraction, which is what a browser
 *         centers it by: every glyph's advance and the kerning between
 *         pairs; `0` for an empty text or a size of `0` or less.
 */
[[nodiscard]] float TextWidth(std::string_view text, const TextStyle &style);

/**
 * @brief The row a line's baseline falls on, as a browser sets the line.
 *
 * The face's ascent and descent at the style's size, from its `hhea` table,
 * stand in the middle of the line, the rest of its height split evenly
 * above and below them as CSS's half-leading is, and the baseline is
 * rounded to the nearest row. WebKit sets the kit's face so at every size
 * from `10` to `16` and both line heights the kit uses; `nextstep_test.cpp`
 * holds rows it was measured at.
 *
 * @param line The line.
 * @param style How it is set.
 * @return The row its capitals stand on, for `TextOrigin::row`; for a size
 *         of `0` or less, which draws nothing, the line's top rounded.
 */
[[nodiscard]] int BaselineRow(const TextLine &line, const TextStyle &style);

/**
 * @brief How tall a line is whose `line-height` is `normal`, as a button's
 *        words are.
 *
 * The face's ascent, descent and line gap at the style's size, from its
 * `hhea` table, each rounded to whole pixels on its own and added, which is
 * what WebKit lays such a line out at: `17` for the kit's `12` px Regular,
 * `18` for its Bold, `16` at `11` px and `14` at `10` px, as measured.
 *
 * @param style How the line is set.
 * @return Its height in pixels; `0` for a size of `0` or less.
 */
[[nodiscard]] int NormalLineHeight(const TextStyle &style);

/**
 * @brief How much of a text fits a room with an ellipsis after it, as CSS's
 *        `text-overflow: ellipsis` cuts a line.
 * @param text UTF-8.
 * @param style How it is set.
 * @param room The pixels there are, to a fraction, any.
 * @return The bytes of @p text that are drawn: all of them where the whole
 *         text fits; otherwise the most whole code points that leave room
 *         for `kEllipsis` after them, `0` where not even that fits.
 */
[[nodiscard]] std::size_t FittingBytes(std::string_view text, const TextStyle &style, float room);

/// What stands after a text cut short: `"…"`, U+2026, in UTF-8.
inline constexpr std::string_view kEllipsis = "\xE2\x80\xA6";

/// What separates the words a paragraph wraps between: `' '`, a space.
inline constexpr char kWordSpace = ' ';

/**
 * @brief Takes a paragraph's next line, as a browser wraps one: the most
 *        whole words that fit the room, or one word alone where not even it
 *        fits.
 *
 * A panel's note draws its lines so, one at a time.
 *
 * @param rest The rest of the paragraph, UTF-8, its words separated by
 *        single `kWordSpace`s; the line and the space it ends at are taken
 *        off its front, which leaves it empty after the last line.
 * @param style How it is set.
 * @param room The pixels across, to a fraction, any.
 * @return The line, a part of @p rest as it was; empty for an empty rest.
 */
std::string_view NextLine(std::string_view &rest, const TextStyle &style, float room);

/**
 * @brief Wraps a paragraph into lines as `NextLine()` takes them: each line
 *        the most whole words that fit the room, or one word alone where not
 *        even it fits, and the space a line ends at left out of both lines.
 *
 * A notification's message wraps so, to know how tall it stands.
 *
 * @param text UTF-8, its words separated by single `kWordSpace`s.
 * @param style How it is set.
 * @param room The pixels across, to a fraction, any.
 * @param lines Where the lines go, from the first, each a part of @p text;
 *        as many as it holds are written, any.
 * @return How many lines the paragraph takes, every one counted whether
 *         @p lines holds it or not; `0` for an empty text.
 */
std::size_t WrapParagraph(std::string_view text, const TextStyle &style, float room, std::span<std::string_view> lines);

/**
 * @brief Draws a text, smoothed or in one bit as its style says.
 * @param canvas Where; what falls outside it is left out.
 * @param origin Where the text's baseline begins.
 * @param text UTF-8; a malformed sequence is the face's glyph for U+FFFD.
 * @param style How it is set.
 * @return Its width, as `TextWidth()` gives it.
 */
float DrawText(Canvas &canvas, TextOrigin origin, std::string_view text, const TextStyle &style);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_TEXT_HPP_
