/**
 * @file pixel_lines.hpp
 * @brief A line of pixels converted from one format to another: the
 *        NeXTdimension's 32-bit pixels to RGB565, and RGB565 to the screens'
 *        `0xAARRGGBB`.
 *
 * Each frame converts the lines of the picture that changed, up to 832 lines
 * of 1120 pixels, so on a 64-bit Arm each line is converted with NEON, 16 or
 * 8 pixels at a step, and the pixels left over one at a time. Elsewhere, and
 * for the left over pixels, each pixel goes through `Rgb565FromRgb()` or
 * `Rgb565ToArgb()` (`rgb565.hpp`). Both ways give the same pixels, which
 * `pixel_lines_test.cpp` checks; on the Mac, an arm64, it runs the NEON way.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PICTURE_PIXEL_LINES_HPP_
#define PRVSLY_CORE_PICTURE_PIXEL_LINES_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

namespace av {

/// Bytes a 32-bit pixel of the NeXTdimension takes in memory: `4`, blue,
/// green, red and an unused alpha in that order.
inline constexpr std::size_t kBgraBytesPerPixel = 4;

/**
 * @brief Converts a line of 32-bit pixels, blue, green, red and unused alpha
 *        bytes in that order, to RGB565; the fastest way the processor has.
 *
 * The NeXT's copy of the NeXTdimension's picture calls it for each line it
 * converts (`ScreenCopy::Convert` in
 * `emulator/previous/screen/screen_copy.cpp`).
 *
 * @param line The pixels' bytes, at least `kBgraBytesPerPixel` for each pixel
 *        of @p out; bytes past those are not read.
 * @param out The converted pixels, any number: red's top 5 bits in bits 15
 *        to 11, green's top 6 in 10 to 5, blue's top 5 in 4 to 0.
 */
void BgraToRgb565(std::span<const std::uint8_t> line, std::span<std::uint16_t> out);

/**
 * @brief Converts a line as `BgraToRgb565()` does, a pixel at a time.
 *
 * `BgraToRgb565()` converts the pixels its vectors leave over this way, and
 * all of them where there are no vectors; the test compares the two.
 *
 * @param line The pixels' bytes, as `BgraToRgb565()` takes them.
 * @param out The converted pixels, as `BgraToRgb565()` gives them.
 */
void BgraToRgb565Portable(std::span<const std::uint8_t> line, std::span<std::uint16_t> out);

/**
 * @brief Converts a line of RGB565 pixels to `0xAARRGGBB`, each as
 *        `Rgb565ToArgb()` does; the fastest way the processor has.
 *
 * The direct display draws the lines of the picture that changed with it
 * (`FrameShadow::Draw` in `frame_shadow.cpp`).
 *
 * @param pixels The RGB565 pixels, at least as many as @p out has.
 * @param out The converted pixels, any number: opaque, each channel's top
 *        bits repeated into its new low bits.
 */
void Rgb565ToArgbLine(std::span<const std::uint16_t> pixels, std::span<std::uint32_t> out);

/**
 * @brief Converts a line as `Rgb565ToArgbLine()` does, a pixel at a time.
 *
 * `Rgb565ToArgbLine()` converts the pixels its vectors leave over this way,
 * and all of them where there are no vectors; the test compares the two.
 *
 * @param pixels The RGB565 pixels, as `Rgb565ToArgbLine()` takes them.
 * @param out The converted pixels, as `Rgb565ToArgbLine()` gives them.
 */
void Rgb565ToArgbLinePortable(std::span<const std::uint16_t> pixels, std::span<std::uint32_t> out);

}  // namespace av

#endif  // PRVSLY_CORE_PICTURE_PIXEL_LINES_HPP_
