/**
 * @file screen_copy.cpp
 * @brief The NeXT's display to an RGB565 frame buffer: see `screen_copy.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/screen/screen_copy.hpp"

#include "core/memory/span_at.hpp"

#include <algorithm>
#include <array>

namespace prvsly {

namespace {

/// Monochrome pixels a byte of video memory holds: `4`, so a shown line is
/// 280 bytes.
constexpr std::size_t kGreyPixelsPerByte = 4;
/// Bytes a colour pixel takes: `2`, so a shown line is 2240 bytes.
constexpr std::size_t kColorBytesPerPixel = 2;
/// The values a byte has: `256`, the rows of `kGreyBytes`.
constexpr std::size_t kByteValues = 256;
/// The bits a byte has: `8`.
constexpr unsigned kBitsPerByte = 8;
/// The bits of a monochrome pixel: `2`, so four greys.
constexpr unsigned kGreyBits = 2;
/// Its bits, at the bottom: `0x3`.
constexpr unsigned kGreyMask = 0x3U;
/// The four greys' step on 8 bits: `0x55`, so grey `0` is `0xFF`, white, `1`
/// is `0xAA`, `2` is `0x55` and `3` is `0x00`, black.
constexpr unsigned kGreyLevelStep = 0x55U;
/// The bits at a colour pixel's bottom that are not shown: `4`.
constexpr unsigned kColorUnusedBits = 4;
/// The colours 12 bits name: `4096`, the entries of `kColors`.
constexpr std::size_t kColorValues = 4096;
/// Red's place in the 12 bits shown: bits 8 to 11, from `8`.
constexpr unsigned kRedShift = 8;
/// Green's: bits 4 to 7, from `4`. Blue's are bits 0 to 3.
constexpr unsigned kGreenShift = 4;
/// A channel's 4 bits: `0xF`.
constexpr unsigned kChannelMask = 0xFU;
/// A 4-bit channel's step on 8 bits: `0x11`, so `0x0` is `0x00` and `0xF` is
/// `0xFF`.
constexpr unsigned kChannelStep = 0x11U;
/// The 5 of red's 8 bits RGB565 keeps, its top ones: `0xF8`.
constexpr unsigned kRed565Mask = 0xF8U;
/// Where they go: up `8`, to bits 11 to 15.
constexpr unsigned kRed565Shift = 8;
/// The 6 of green's 8 bits RGB565 keeps, its top ones: `0xFC`.
constexpr unsigned kGreen565Mask = 0xFCU;
/// Where they go: up `3`, to bits 5 to 10.
constexpr unsigned kGreen565Shift = 3;
/// Blue's 8 bits shifted down to their top 5: `3`, to bits 0 to 4.
constexpr unsigned kBlue565Shift = 3;

/**
 * @brief A colour as RGB565.
 * @param red Red, `0` to `255`; its top 5 bits are kept.
 * @param green Green, `0` to `255`; its top 6 bits are kept.
 * @param blue Blue, `0` to `255`; its top 5 bits are kept.
 * @return The pixel: red in bits 15 to 11, green in 10 to 5, blue in 4 to 0.
 */
constexpr std::uint16_t Rgb565(unsigned red, unsigned green, unsigned blue) {
  return static_cast<std::uint16_t>(((red & kRed565Mask) << kRed565Shift) | ((green & kGreen565Mask) << kGreen565Shift) |
                                    (blue >> kBlue565Shift));
}

/// The four monochrome pixels of a byte of video memory, as RGB565.
using GreyPixels = std::array<std::uint16_t, kGreyPixelsPerByte>;

/// Each byte of monochrome video memory as its four pixels, the first in
/// the byte's top bits; grey `0` is white, `0xFFFF`, and `3` black, `0x0000`
/// (`kGreyLevelStep`). `Convert()` looks each byte of a line up here.
constexpr std::array<GreyPixels, kByteValues> kGreyBytes = [] {
  std::array<GreyPixels, kByteValues> table{};
  for (unsigned byte = 0; byte < kByteValues; ++byte) {
    for (unsigned pixel = 0; pixel < kGreyPixelsPerByte; ++pixel) {
      const unsigned shift = kBitsPerByte - (kGreyBits * (pixel + 1));
      const unsigned level = (~(byte >> shift) & kGreyMask) * kGreyLevelStep;
      table.at(byte).at(pixel) = Rgb565(level, level, level);
    }
  }
  return table;
}();

/// Each colour of the 12 bits a colour pixel shows, red at the top, as
/// RGB565: `0x000` is black, `0x0000`, and `0xFFF` white, `0xFFFF`.
/// `Convert()` looks each colour pixel up here, its 4 unshown bits dropped.
constexpr std::array<std::uint16_t, kColorValues> kColors = [] {
  std::array<std::uint16_t, kColorValues> table{};
  for (unsigned color = 0; color < kColorValues; ++color) {
    table.at(color) = Rgb565(((color >> kRedShift) & kChannelMask) * kChannelStep,
                             ((color >> kGreenShift) & kChannelMask) * kChannelStep,
                             (color & kChannelMask) * kChannelStep);
  }
  return table;
}();

/**
 * @brief The bytes of a line of video memory that are shown.
 * @param format The display's format.
 * @return The bytes: `4480` on a NeXTdimension, `2240` in color and `280` in monochrome.
 */
constexpr std::size_t ShownBytes(const VideoFormat &format) {
  if (format.dimension) {
    return kNextScreenWidth * kDimensionBytesPerPixel;
  }
  return format.color ? kNextScreenWidth * kColorBytesPerPixel : kNextScreenWidth / kGreyPixelsPerByte;
}

/**
 * @brief The bytes from one line of video memory to the next.
 * @param format The display's format.
 * @return The bytes: on a NeXTdimension `kDimensionLineBytes`; on a Turbo
 *         the shown bytes, `ShownBytes()`; on the others `2304` in colour
 *         and `288` in monochrome, with `kUnshownPixels` more.
 */
constexpr std::size_t LineBytes(VideoFormat format) {
  if (format.dimension) {
    return kDimensionLineBytes;
  }
  if (format.turbo) {
    return ShownBytes(format);
  }
  const std::size_t pixels = kNextScreenWidth + kUnshownPixels;
  return format.color ? pixels * kColorBytesPerPixel : pixels / kGreyPixelsPerByte;
}

}  // namespace

void ScreenCopy::Attach(std::span<std::uint16_t> pixels, std::size_t pitch) {
  m_Pixels = pixels;
  m_nPitch = pitch;
  m_bValid = false;
}

bool ScreenCopy::Copy(std::span<const std::uint8_t> video, VideoFormat format, bool force, ScreenRowMarks *stored) {
  if (m_nPitch < kNextScreenWidth || m_Pixels.size() < m_nPitch * kNextScreenHeight) {
    return false;
  }
  if (video.empty()) {
    const bool blank = m_bValid || force;
    if (blank) {
      Blank();
      m_bValid = false;
    }
    return blank;
  }
  const std::size_t shown = ShownBytes(format);
  const std::size_t stride = LineBytes(format);
  if (video.size() < (stride * (kNextScreenHeight - 1)) + shown) {
    return false;
  }
  const bool marked = stored != nullptr;
  if (!marked && m_Seen.Empty() && !m_Seen.Allocate(ShownBytes(VideoFormat{.dimension = true}) * kNextScreenHeight)) {
    return false;
  }
  if (format.color != m_Format.color || format.turbo != m_Format.turbo || format.dimension != m_Format.dimension ||
      marked != m_bMarked || force) {
    m_Format = format;
    m_bMarked = marked;
    m_bValid = false;
  }
  const std::size_t redraw_from = std::min(m_nRedrawFirst, kNextScreenHeight);
  const std::size_t redraw_to = redraw_from + std::min(m_nRedrawCount, kNextScreenHeight - redraw_from);
  m_nRedrawFirst = 0;
  m_nRedrawCount = 0;
  bool copied = false;
  for (std::size_t y = 0; y < kNextScreenHeight; ++y) {
    const std::span<const std::uint8_t> line = video.subspan(y * stride, shown);
    const bool redrawn = y >= redraw_from && y < redraw_to;
    // Asked first for every line, so a line converted for another reason
    // has its mark taken as well, before it is read.
    const bool changed = Changed(y, line, stored);
    if (m_bValid && !redrawn && !changed) {
      continue;
    }
    Convert(line, format, m_Pixels.subspan(y * m_nPitch, kNextScreenWidth));
    copied = true;
  }
  m_bValid = true;
  return copied;
}

void ScreenCopy::Invalidate() {
  m_bValid = false;
}

void ScreenCopy::RedrawRows(std::size_t first, std::size_t count) {
  m_nRedrawFirst = first;
  m_nRedrawCount = count;
}

bool ScreenCopy::Changed(std::size_t row, std::span<const std::uint8_t> line, ScreenRowMarks *stored) {
  if (stored != nullptr) {
    return stored->Take(row);
  }
  const std::span<std::uint8_t> seen = m_Seen.Span().subspan(row * line.size(), line.size());
  if (std::ranges::equal(line, seen)) {
    return false;
  }
  std::ranges::copy(line, seen.begin());
  return true;
}

void ScreenCopy::Convert(std::span<const std::uint8_t> line, const VideoFormat &format, std::span<std::uint16_t> out) {
  if (format.dimension) {
    for (std::size_t pixel = 0; pixel < kNextScreenWidth; ++pixel) {
      const unsigned blue = At(line, pixel * kDimensionBytesPerPixel);
      const unsigned green = At(line, (pixel * kDimensionBytesPerPixel) + 1);
      const unsigned red = At(line, (pixel * kDimensionBytesPerPixel) + 2);
      At(out, pixel) = Rgb565(red, green, blue);
    }
    return;
  }
  if (format.color) {
    for (std::size_t pixel = 0; pixel < kNextScreenWidth; ++pixel) {
      const unsigned high = At(line, pixel * kColorBytesPerPixel);
      const unsigned low = At(line, (pixel * kColorBytesPerPixel) + 1);
      const unsigned word = (high << kBitsPerByte) | low;
      At(out, pixel) = At(std::span{kColors}, word >> kColorUnusedBits);
    }
    return;
  }
  auto pixel = out.begin();
  for (const std::uint8_t byte : line) {
    pixel = std::ranges::copy(At(std::span{kGreyBytes}, byte), pixel).out;
  }
}

void ScreenCopy::Blank() {
  for (std::size_t y = 0; y < kNextScreenHeight; ++y) {
    std::ranges::fill(m_Pixels.subspan(y * m_nPitch, kNextScreenWidth), std::uint16_t{0});
  }
}

}  // namespace prvsly
