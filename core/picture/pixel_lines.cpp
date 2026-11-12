/**
 * @file pixel_lines.cpp
 * @brief A line of pixels converted from one format to another: see
 *        `pixel_lines.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/picture/pixel_lines.hpp"

#include "core/memory/span_at.hpp"
#include "core/picture/rgb565.hpp"

#include <algorithm>

#if defined(__aarch64__)
#include <arm_neon.h>
#endif

namespace av {

namespace {

/// Where blue lies in a 32-bit pixel's bytes: byte `0`.
constexpr std::size_t kBlueByte = 0;
/// Where green lies: byte `1`.
constexpr std::size_t kGreenByte = 1;
/// Where red lies: byte `2`. Byte `3` is the unused alpha.
constexpr std::size_t kRedByte = 2;

#if defined(__aarch64__)

/// The 32-bit pixels one NEON step converts to RGB565: `16`, one 16-byte
/// register of each channel.
constexpr std::size_t kBgraStep = 16;
/// The RGB565 pixels one NEON step converts to `0xAARRGGBB`: `8`, one
/// 16-byte register of them.
constexpr std::size_t kRgb565Step = 8;
/// How far a channel byte moves up into a 16-bit lane, so its top bits are
/// the lane's top bits: `8`.
constexpr int kByteToTop = 8;
/// How far green moves down from a lane's top to its RGB565 place, below
/// red's 5 bits: `5`.
constexpr int kGreenInsert = 5;
/// How far blue moves down from a lane's top to its RGB565 place, below
/// red's 5 and green's 6 bits: `11`.
constexpr int kBlueInsert = 11;
/// How far an RGB565 pixel moves down so that its top byte holds red's 5 bits
/// and green's top 3: `8`.
constexpr int kTopByte = 8;
/// How far it moves down so that a byte holds green's 6 bits and blue's top
/// 2: `3`.
constexpr int kGreenByteShift = 3;
/// How far a five-bit channel at a byte's top moves down to fill the byte's
/// low bits with its own top bits: `5`.
constexpr int kFiveRepeat = 5;
/// How far green's six bits at a byte's top move down to do the same: `6`.
constexpr int kSixRepeat = 6;
/// How far blue's five bits at a byte's bottom move up to the byte's top:
/// `3`.
constexpr int kBlueToTop = 3;
/// The alpha byte of an opaque pixel: `0xFF`.
constexpr std::uint8_t kOpaqueAlpha = 0xFF;

/// The pixels of half a NEON step, whose channels fill a 64-bit register
/// each: `8`.
constexpr std::size_t kHalfBgraStep = kBgraStep / 2;

/** @brief The channels of half a step's pixels, one byte each in a lane. */
struct HalfChannels {
  uint8x8_t red{};    ///< The pixels' red bytes; `0` at the start.
  uint8x8_t green{};  ///< Their green bytes; `0` at the start.
  uint8x8_t blue{};   ///< Their blue bytes; `0` at the start.
};

/**
 * @brief Half a step's pixels as RGB565.
 * @param channels Their channels.
 * @return The pixels, red's top 5 bits at the top, then green's top 6, then
 *         blue's top 5, as `Rgb565FromRgb()` makes them.
 */
inline uint16x8_t PackRgb565(const HalfChannels &channels) {
  const uint16x8_t with_red = vshll_n_u8(channels.red, kByteToTop);
  const uint16x8_t with_green = vsriq_n_u16(with_red, vshll_n_u8(channels.green, kByteToTop), kGreenInsert);
  return vsriq_n_u16(with_green, vshll_n_u8(channels.blue, kByteToTop), kBlueInsert);
}

/**
 * @brief Converts the pixels of a line in steps of `kBgraStep` with NEON.
 * @param line The pixels' bytes, `kBgraBytesPerPixel` for each pixel of
 *        @p out.
 * @param out The converted pixels.
 * @return The pixels converted, the largest multiple of `kBgraStep` that
 *         @p out holds; the caller converts the others.
 */
std::size_t BgraToRgb565Vector(std::span<const std::uint8_t> line, std::span<std::uint16_t> out) {
  const std::size_t whole = out.size() - (out.size() % kBgraStep);
  for (std::size_t pixel = 0; pixel < whole; pixel += kBgraStep) {
    const uint8x16x4_t channels = vld4q_u8(line.subspan(pixel * kBgraBytesPerPixel, kBgraStep * kBgraBytesPerPixel).data());
    const uint8x16_t blue = channels.val[kBlueByte];
    const uint8x16_t green = channels.val[kGreenByte];
    const uint8x16_t red = channels.val[kRedByte];
    const std::span<std::uint16_t> target = out.subspan(pixel, kBgraStep);
    vst1q_u16(target.data(), PackRgb565({.red = vget_low_u8(red), .green = vget_low_u8(green), .blue = vget_low_u8(blue)}));
    vst1q_u16(target.subspan(kHalfBgraStep).data(),
              PackRgb565({.red = vget_high_u8(red), .green = vget_high_u8(green), .blue = vget_high_u8(blue)}));
  }
  return whole;
}

/**
 * @brief Converts the pixels of a line in steps of `kRgb565Step` with NEON.
 * @param pixels The RGB565 pixels, at least as many as @p out has.
 * @param out The converted pixels, `0xAARRGGBB`, little endian in memory as
 *        blue, green, red and alpha bytes.
 * @return The pixels converted, the largest multiple of `kRgb565Step` that
 *         @p out holds; the caller converts the others.
 */
std::size_t Rgb565ToArgbVector(std::span<const std::uint16_t> pixels, std::span<std::uint32_t> out) {
  const std::size_t whole = out.size() - (out.size() % kRgb565Step);
  const uint8x8_t alpha = vdup_n_u8(kOpaqueAlpha);
  for (std::size_t pixel = 0; pixel < whole; pixel += kRgb565Step) {
    const uint16x8_t source = vld1q_u16(pixels.subspan(pixel, kRgb565Step).data());
    // Each channel at its byte's top, then its top bits repeated below it.
    const uint8x8_t red_top = vshrn_n_u16(source, kTopByte);
    const uint8x8_t green_top = vshrn_n_u16(source, kGreenByteShift);
    const uint8x8_t blue_top = vshl_n_u8(vmovn_u16(source), kBlueToTop);
    uint8x8x4_t argb{};
    argb.val[kBlueByte] = vsri_n_u8(blue_top, blue_top, kFiveRepeat);
    argb.val[kGreenByte] = vsri_n_u8(green_top, green_top, kSixRepeat);
    argb.val[kRedByte] = vsri_n_u8(red_top, red_top, kFiveRepeat);
    argb.val[kBgraBytesPerPixel - 1] = alpha;
    // The target's words are little endian, so blue is each one's first byte.
    vst4_u8(reinterpret_cast<std::uint8_t *>(out.subspan(pixel, kRgb565Step).data()), argb);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): NEON stores bytes
  }
  return whole;
}

#endif  // defined(__aarch64__)

}  // namespace

void BgraToRgb565Portable(std::span<const std::uint8_t> line, std::span<std::uint16_t> out) {
  for (std::size_t pixel = 0; pixel < out.size(); ++pixel) {
    const std::size_t start = pixel * kBgraBytesPerPixel;
    prvsly::At(out, pixel) = Rgb565FromRgb(prvsly::At(line, start + kRedByte), prvsly::At(line, start + kGreenByte),
                                           prvsly::At(line, start + kBlueByte));
  }
}

void BgraToRgb565(std::span<const std::uint8_t> line, std::span<std::uint16_t> out) {
  std::size_t done = 0;
#if defined(__aarch64__)
  done = BgraToRgb565Vector(line, out);
#endif
  BgraToRgb565Portable(line.subspan(done * kBgraBytesPerPixel), out.subspan(done));
}

void Rgb565ToArgbLinePortable(std::span<const std::uint16_t> pixels, std::span<std::uint32_t> out) {
  std::ranges::transform(pixels.first(out.size()), out.begin(), Rgb565ToArgb);
}

void Rgb565ToArgbLine(std::span<const std::uint16_t> pixels, std::span<std::uint32_t> out) {
  std::size_t done = 0;
#if defined(__aarch64__)
  done = Rgb565ToArgbVector(pixels, out);
#endif
  Rgb565ToArgbLinePortable(pixels.subspan(done), out.subspan(done));
}

}  // namespace av
