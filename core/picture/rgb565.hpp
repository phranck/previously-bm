/**
 * @file rgb565.hpp
 * @brief The emulator's RGB565 pixels as the screens' 32-bit pixels, and a
 *        color's eight-bit channels as an RGB565 pixel.
 *
 * The emulator draws RGB565. The direct display driver's buffers and the
 * Pi 5's framebuffer are `0xAARRGGBB`, so each pixel shown there is widened:
 * a channel's top bits are repeated into its new low bits, so that the
 * brightest value stays the brightest and white stays white. A color in
 * eight-bit channels narrows the other way, each channel keeping its top
 * bits. Where the channels lie is `core/picture/rgb565.h`'s.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PICTURE_RGB565_HPP_
#define PRVSLY_CORE_PICTURE_RGB565_HPP_

#include "core/picture/rgb565.h"

#include <cstdint>

namespace av {

namespace rgb565 {

/// Red's lowest bit in an RGB565 pixel, `11`, as `rgb565.h` has it.
constexpr unsigned kRedShift = PRVSLY_RGB565_RED_SHIFT;
/// Green's lowest bit in an RGB565 pixel, `5`, as `rgb565.h` has it. Blue's
/// is bit `0`.
constexpr unsigned kGreenShift = PRVSLY_RGB565_GREEN_SHIFT;
/// The largest red, `0x1F`, as `rgb565.h` has it.
constexpr std::uint32_t kRedMax = PRVSLY_RGB565_RED_MAX;
/// The largest green, `0x3F`, as `rgb565.h` has it.
constexpr std::uint32_t kGreenMax = PRVSLY_RGB565_GREEN_MAX;
/// The largest blue, `0x1F`, as `rgb565.h` has it.
constexpr std::uint32_t kBlueMax = PRVSLY_RGB565_BLUE_MAX;
/// The bits a five-bit channel lacks to fill a byte: `3`. Widened, red and
/// blue move up this far; narrowed, a byte moves down this far.
constexpr unsigned kFiveUp = 3;
/// How far a five-bit channel moves down so that its top `3` bits fill the
/// widened byte's low bits: `2`.
constexpr unsigned kFiveDown = 2;
/// The bits green's six lack to fill a byte: `2`. Widened, green moves up
/// this far; narrowed, a byte moves down this far.
constexpr unsigned kSixUp = 2;
/// How far green moves down so that its top `2` bits fill the widened
/// byte's low bits: `4`.
constexpr unsigned kSixDown = 4;
/// Red's lowest bit in `0xAARRGGBB`: `16`.
constexpr unsigned kArgbRedShift = 16;
/// Green's lowest bit in `0xAARRGGBB`: `8`. Blue's is bit `0`.
constexpr unsigned kArgbGreenShift = 8;
/// An opaque pixel's alpha byte in `0xAARRGGBB`: `0xFF000000`. Every pixel
/// `Rgb565ToArgb()` widens carries it, and the Pi's framebuffer clears to it
/// (`boards/raspberry-pi/picture/framebuffer_screen.cpp`).
constexpr std::uint32_t kOpaque = 0xFF000000;

}  // namespace rgb565

/**
 * @brief An RGB565 pixel as a 32-bit one.
 *
 * The emulator's picture reaches both boards' screens through it: the
 * direct display driver's frames (`core/picture/frame_shadow.cpp`, a line at
 * a time with `Rgb565ToArgbLine()` in `core/picture/pixel_lines.hpp`, which
 * gives the same pixels) and the Pi's framebuffer
 * (`boards/raspberry-pi/picture/framebuffer_screen.cpp`).
 *
 * @param pixel Any RGB565 pixel: red in bits 15:11, green in 10:5, blue in
 *              4:0.
 * @return It as `0xFFRRGGBB`: `0x0000` as opaque black, `0xFFFF` as opaque
 *         white, and each channel's top bits repeated into its new low bits.
 */
[[nodiscard]] constexpr std::uint32_t Rgb565ToArgb(std::uint16_t pixel) {
  using namespace rgb565;
  const std::uint32_t red = (std::uint32_t{pixel} >> kRedShift) & kRedMax;
  const std::uint32_t green = (std::uint32_t{pixel} >> kGreenShift) & kGreenMax;
  const std::uint32_t blue = std::uint32_t{pixel} & kBlueMax;
  return kOpaque | ((red << kFiveUp | red >> kFiveDown) << kArgbRedShift) |
         ((green << kSixUp | green >> kSixDown) << kArgbGreenShift) | (blue << kFiveUp | blue >> kFiveDown);
}

/**
 * @brief A color's eight-bit channels as an RGB565 pixel.
 *
 * Each channel keeps its top bits, so `0xFF` is a channel's largest value
 * and `0x00` its smallest. A gray of `0x55` becomes `0x52AA`, which
 * `Rgb565ToArgb()` shows as `0xFF525552`.
 *
 * @param red Red, from `0` to `255`.
 * @param green Green, from `0` to `255`.
 * @param blue Blue, from `0` to `255`.
 * @return The pixel: red in bits 15:11, green in 10:5, blue in 4:0.
 */
[[nodiscard]] constexpr std::uint16_t Rgb565FromRgb(std::uint8_t red, std::uint8_t green, std::uint8_t blue) {
  using namespace rgb565;
  return static_cast<std::uint16_t>((std::uint32_t{red} >> kFiveUp) << kRedShift |
                                    (std::uint32_t{green} >> kSixUp) << kGreenShift |
                                    std::uint32_t{blue} >> kFiveUp);
}

}  // namespace av

#endif  // PRVSLY_CORE_PICTURE_RGB565_HPP_
