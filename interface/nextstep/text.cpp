/**
 * @file text.cpp
 * @brief Text in the admin's face, drawn smoothed or in one bit: see `text.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/text.hpp"

#include "core/memory/span_at.hpp"
#include "core/text/utf8.hpp"

#include "prvsly_kit_faces.hpp"

#include <stb_truetype.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <span>

namespace prvsly::nextstep {

namespace {

/// The largest glyph drawn, in pixels a side: `64`. A capital of the
/// kit's largest text at twice its size is under 30; a glyph larger than
/// this is left out rather than drawn into memory it doesn't fit.
constexpr int kGlyphRoom = 64;

/// The share of a line's height beyond the face's that CSS puts above the
/// face, its half-leading: `0.5`, the other half going below.
constexpr float kHalfLeading = 0.5F;

/** @brief One of the faces, set up on its first use. */
struct Face {
  stbtt_fontinfo info{};  ///< What stb_truetype knows of it; filled in by `stbtt_InitFont`.
  bool tried = false;     ///< Whether setting it up was tried; `false` until the first use.
  bool ready = false;     ///< Whether it was set up; `false` for a file stb_truetype refused.
};

/**
 * @brief A style's face, set up on its first use.
 * @param style The style; its weight chooses the face.
 * @return What stb_truetype knows of it, or `nullptr` where it refused the
 *         file, which leaves every text in that face undrawn.
 */
const stbtt_fontinfo *FaceOf(const TextStyle &style) {
  // Core 1 alone draws the menu, so these are set up without a lock.
  static Face regular;
  static Face bold;
  const bool is_bold = style.weight == Weight::Bold;
  Face &face = is_bold ? bold : regular;
  if (!face.tried) {
    face.tried = true;
    const std::uint8_t *bytes = is_bold ? kit::kHerosBold.data() : kit::kHerosRegular.data();
    face.ready = stbtt_InitFont(&face.info, bytes, stbtt_GetFontOffsetForIndex(bytes, 0)) != 0;
  }
  return face.ready ? &face.info : nullptr;
}

/**
 * @brief Sets a text: hands each glyph and its place along the baseline to
 *        a visitor, and says how far the text reaches.
 * @param text UTF-8.
 * @param style How it is set.
 * @param visit Called for each glyph with the face, its scale, its code
 *        point and its place in pixels from the text's start, a fraction
 *        of a pixel included.
 * @return The text's advance in pixels, a fraction included; `0` for an
 *         empty text, a size of `0` or less, or a face that isn't there.
 */
template <typename Visit>
float Set(std::string_view text, const TextStyle &style, Visit visit) {
  const stbtt_fontinfo *face = FaceOf(style);
  if (face == nullptr || style.size <= 0) {
    return 0.0F;
  }
  const float scale = stbtt_ScaleForMappingEmToPixels(face, static_cast<float>(style.size));
  float place = 0.0F;
  while (!text.empty()) {
    const Utf8Step step = NextCodePoint(text);
    text.remove_prefix(step.bytes);
    const auto code_point = static_cast<int>(step.code_point);
    visit(face, scale, code_point, place);
    int advance = 0;
    int bearing = 0;
    stbtt_GetCodepointHMetrics(face, code_point, &advance, &bearing);
    place += static_cast<float>(advance) * scale;
    if (!text.empty()) {
      const auto next = static_cast<int>(NextCodePoint(text).code_point);
      place += static_cast<float>(stbtt_GetCodepointKernAdvance(face, code_point, next)) * scale;
    }
  }
  return place;
}

/** @brief A glyph's color and how its edges are drawn. */
struct GlyphInk {
  std::uint16_t color = 0;                     ///< The color, RGB565; black by default.
  Rendering rendering = Rendering::Smoothed;   ///< Smoothed by default.
};

/// The least coverage a pixel takes a one-bit glyph's color at: half of
/// `kFullCoverage`, rounded up, so a pixel the outline covers half of or more
/// is ink and every other is left as it is.
constexpr std::uint8_t kOneBitThreshold = (kFullCoverage / 2) + 1;

/** @brief Which glyph is drawn, at which scale, and where inside its pixel. */
struct Glyph {
  const stbtt_fontinfo *face = nullptr;  ///< The face.
  float scale = 0.0F;                    ///< Its scale for the size.
  int code_point = 0;                    ///< The glyph's code point.
  float shift = 0.0F;                    ///< Its place right of the whole pixel, from `0` up to `1`.
};

/**
 * @brief A pixel's coverage as drawn.
 * @param share The share of the pixel the outline covers, of `kFullCoverage`.
 * @param rendering How the glyph's edges are drawn.
 * @return @p share smoothed; in one bit, `kFullCoverage` from
 *         `kOneBitThreshold` up and `0` below it.
 */
std::uint8_t DrawnCoverage(std::uint8_t share, Rendering rendering) {
  if (rendering == Rendering::Smoothed) {
    return share;
  }
  return share >= kOneBitThreshold ? kFullCoverage : 0;
}

/**
 * @brief Draws one glyph, smoothed or in one bit.
 * @param canvas Where.
 * @param origin The glyph's baseline's left end, in whole pixels.
 * @param glyph Which glyph, at which scale and fraction of a pixel.
 * @param ink The color, RGB565, and how its edges are drawn.
 */
void DrawGlyph(Canvas &canvas, Point origin, const Glyph &glyph, GlyphInk ink) {
  int left = 0;
  int top = 0;
  int right = 0;
  int bottom = 0;
  stbtt_GetCodepointBitmapBoxSubpixel(glyph.face, glyph.code_point, glyph.scale, glyph.scale, glyph.shift, 0.0F, &left,
                                      &top, &right, &bottom);
  const int width = right - left;
  const int height = bottom - top;
  if (width <= 0 || height <= 0 || width > kGlyphRoom || height > kGlyphRoom) {
    return;
  }
  std::array<std::uint8_t, static_cast<std::size_t>(kGlyphRoom) * kGlyphRoom> coverage{};
  stbtt_MakeCodepointBitmapSubpixel(glyph.face, coverage.data(), width, height, kGlyphRoom, glyph.scale, glyph.scale,
                                    glyph.shift, 0.0F, glyph.code_point);
  for (int row = 0; row < height; ++row) {
    for (int column = 0; column < width; ++column) {
      const std::uint8_t share =
          At(std::span{coverage}, (static_cast<std::size_t>(row) * kGlyphRoom) + static_cast<std::size_t>(column));
      canvas.Blend({.column = origin.column + left + column, .row = origin.row + top + row},
                   {.color = ink.color, .coverage = DrawnCoverage(share, ink.rendering)});
    }
  }
}

}  // namespace

float TextWidth(std::string_view text, const TextStyle &style) {
  return Set(text, style, [](const stbtt_fontinfo *, float, int, float) {});
}

int NormalLineHeight(const TextStyle &style) {
  const stbtt_fontinfo *face = FaceOf(style);
  if (face == nullptr || style.size <= 0) {
    return 0;
  }
  int ascent = 0;
  int descent = 0;
  int gap = 0;
  stbtt_GetFontVMetrics(face, &ascent, &descent, &gap);
  const float scale = stbtt_ScaleForMappingEmToPixels(face, static_cast<float>(style.size));
  // The face counts its descent below the baseline as negative.
  return static_cast<int>(std::lround(static_cast<float>(ascent) * scale) + std::lround(-static_cast<float>(descent) * scale) +
                          std::lround(static_cast<float>(gap) * scale));
}

std::size_t FittingBytes(std::string_view text, const TextStyle &style, float room) {
  if (TextWidth(text, style) <= room) {
    return text.size();
  }
  const float left = room - TextWidth(kEllipsis, style);
  std::size_t fitting = 0;
  std::string_view rest = text;
  while (!rest.empty()) {
    const std::size_t next = fitting + NextCodePoint(rest).bytes;
    if (TextWidth(text.substr(0, next), style) > left) {
      break;
    }
    fitting = next;
    rest = text.substr(fitting);
  }
  return fitting;
}

std::string_view NextLine(std::string_view &rest, const TextStyle &style, float room) {
  // The most words that fit, or the first word alone where none does.
  std::size_t end = rest.find(kWordSpace);
  std::size_t fits = end == std::string_view::npos ? rest.size() : end;
  while (end != std::string_view::npos) {
    const std::size_t next = rest.find(kWordSpace, end + 1);
    const std::size_t candidate = next == std::string_view::npos ? rest.size() : next;
    if (TextWidth(rest.substr(0, candidate), style) > room) {
      break;
    }
    fits = candidate;
    end = next;
  }
  const std::string_view line = rest.substr(0, fits);
  rest = fits < rest.size() ? rest.substr(fits + 1) : std::string_view{};
  return line;
}

std::size_t WrapParagraph(std::string_view text, const TextStyle &style, float room, std::span<std::string_view> lines) {
  std::size_t count = 0;
  std::string_view rest = text;
  while (!rest.empty()) {
    const std::string_view line = NextLine(rest, style, room);
    if (count < lines.size()) {
      At(lines, count) = line;
    }
    ++count;
  }
  return count;
}

int BaselineRow(const TextLine &line, const TextStyle &style) {
  const stbtt_fontinfo *face = FaceOf(style);
  if (face == nullptr || style.size <= 0) {
    return static_cast<int>(std::lround(line.top));
  }
  int ascent = 0;
  int descent = 0;
  stbtt_GetFontVMetrics(face, &ascent, &descent, nullptr);
  const float scale = stbtt_ScaleForMappingEmToPixels(face, static_cast<float>(style.size));
  const float above = static_cast<float>(ascent) * scale;
  // The face counts its descent below the baseline as negative.
  const float below = -static_cast<float>(descent) * scale;
  const float leading = static_cast<float>(line.height) - above - below;
  return static_cast<int>(std::lround(line.top + (leading * kHalfLeading) + above));
}

float DrawText(Canvas &canvas, TextOrigin origin, std::string_view text, const TextStyle &style) {
  const GlyphInk ink{.color = Color565(style.color), .rendering = style.rendering};
  return Set(text, style, [&canvas, origin, ink](const stbtt_fontinfo *face, float scale, int code_point, float place) {
    const float whole = std::floor(origin.column + place);
    // Only a place on the canvas or a glyph's width left of it can show,
    // and only such a place converts to a column without overflowing.
    if (!(whole >= static_cast<float>(-kGlyphRoom) && whole <= static_cast<float>(canvas.Width()))) {
      return;
    }
    DrawGlyph(canvas, {.column = static_cast<int>(whole), .row = origin.row},
              {.face = face, .scale = scale, .code_point = code_point, .shift = origin.column + place - whole}, ink);
  });
}

}  // namespace prvsly::nextstep
