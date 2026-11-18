/**
 * @file boot_layout.hpp
 * @brief Where the boot screen's device and wordmark stand on a screen, and
 *        the gradient behind them.
 *
 * The boot screen shows the NeXT the emulator runs as a photo on a radial
 * gradient, with the wordmark under it, as phranck set it on November 17,
 * 2026 (#450): a cube for the NeXT Computer and the NeXTcube, a station for
 * the NeXTstation; the device centered across and its middle at
 * `kDeviceMiddle` of the screen's height; its size set for a screen of
 * `kSetRows` rows and scaled with the screen's height; the gradient over the
 * whole screen, its middle behind the device, `kBackdropMiddle` there and
 * `kBackdropEdge` from `kBackdropReach` out, blended between in linear light
 * as phranck's two mockups have it (the radius and the blend fit them to
 * 0.64 of a level, measured on November 18, 2026).
 *
 * Knows nothing of a photo beyond its size, so `boot_layout_test.cpp` tests
 * it on the host.
 *
 * `docs/f12-mockup/boot.html` lays the boot screen out with the same values
 * and names each constant it copies. That page is served on its own and
 * can't read this header, so a change here is made there as well.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_BOOT_BOOT_LAYOUT_HPP_
#define PRVSLY_CORE_BOOT_BOOT_LAYOUT_HPP_

#include "core/memory/heap_array.hpp"
#include "core/next/next_choices.hpp"
#include "core/picture/dither.hpp"

#include <cstdint>

namespace prvsly::boot {

/** @brief The device the boot screen shows. */
enum class Device : std::uint8_t {
  Cube,     ///< The cube, for the NeXT Computer and the NeXTcube; the default.
  Station,  ///< The slab, for every NeXTstation.
};

/**
 * @brief The device a NeXT is.
 * @param model Its board (`next::Machine::model`).
 * @return `Device::Station` for the NeXTstation's, `Device::Cube` for the
 *         others.
 */
[[nodiscard]] Device DeviceOf(next::Model model);

/// The rows the sizes are set for: `1536`, the screen of 2048 by 1536 phranck
/// set them on.
inline constexpr int kSetRows = 1536;
/// The side of the square the cube's photo is fitted into on a screen of
/// `kSetRows` rows: `512`.
inline constexpr int kCubeSide = 512;
/// The side of the square the station's photo is fitted into there: `640`,
/// which the slab fills across.
inline constexpr int kStationSide = 640;
/// Where the device's middle stands, as a share of the screen's height from
/// its top: `0.45`, a little above the middle.
inline constexpr double kDeviceMiddle = 0.45;
/// The rows the wordmark's size is set for: `540`. A screen of whole
/// multiples of it draws each of the wordmark's pixels that many times
/// across and down, as the pixel font wants, and a smaller one once.
inline constexpr int kWordmarkRows = 540;
/// The rows between the device's foot and the wordmark at that size: `28`.
inline constexpr int kWordmarkGap = 28;
/// The gradient's color behind the device's middle: `0x232323`.
inline constexpr std::uint32_t kBackdropMiddle = 0x232323U;
/// Its color from `kBackdropReach` out, the screen's corners among it:
/// `0x111111`.
inline constexpr std::uint32_t kBackdropEdge = 0x111111U;
/// How far from the middle the gradient reaches `kBackdropEdge` on a screen
/// of `kSetRows` rows, in pixels: `1132`, `1105` of the mockups' `1500`.
inline constexpr int kBackdropReach = 1132;

/** @brief A width and a height in pixels. */
struct Size {
  int width = 0;   ///< The columns, from `0` up; `0` by default.
  int height = 0;  ///< The rows, from `0` up; `0` by default.
};

/** @brief A rectangle of a screen's pixels. */
struct Box {
  int left = 0;    ///< Its left column, any; `0` by default.
  int top = 0;     ///< Its top row, any; `0` by default.
  int width = 0;   ///< Its columns, from `0` up; `0` by default, empty.
  int height = 0;  ///< Its rows, from `0` up; `0` by default, empty.
};

/** @brief Where the boot screen's parts stand on a screen. */
struct Layout {
  Box device;  ///< The device's photo, as large as it is drawn; empty by default.
  /// The wordmark, its pixels `wordmark_scale` times across and down; empty
  /// by default.
  Box wordmark;
  /// How many screen pixels across and down each of the wordmark's takes,
  /// from `1` up; `1` by default.
  int wordmark_scale = 1;
  /// The gradient's middle, in columns from the screen's left edge, a real
  /// number; `0` by default.
  double middle_column = 0.0;
  /// Its middle in rows from the top, likewise; `0` by default.
  double middle_row = 0.0;
  /// How far from the middle it reaches `kBackdropEdge`, in pixels:
  /// `kBackdropReach` scaled from `kSetRows` to the screen's rows; `0` by
  /// default, which shows the edge's color everywhere.
  double reach = 0.0;
};

/**
 * @brief Lays the boot screen out.
 * @param screen The screen's size; a side below `1` lays out nothing.
 * @param device The device shown.
 * @param photo The size of its photo; a side below `1` lays out nothing.
 * @param wordmark The size of the wordmark at its own pixels; a side below
 *        `1` leaves the wordmark empty.
 * @return Where the parts stand. The device is its side scaled from
 *         `kSetRows` to the screen's rows, its photo fitted into that square
 *         with its shape kept, centered across and its middle at
 *         `kDeviceMiddle` of the rows; the wordmark centered across,
 *         `kWordmarkGap` rows under the device at its scale; the gradient's
 *         middle at the device's.
 */
[[nodiscard]] Layout LayOut(Size screen, Device device, Size photo, Size wordmark);

/// The gradient's colors kept for each pixel of distance from its middle:
/// `4`. A pixel takes the color at its distance rounded to a quarter pixel,
/// at most a 130th of one of a byte's steps off the exact one on a screen of
/// `600` rows, and less on a larger one: a 350th on `kSetRows`.
inline constexpr int kShadesPerPixel = 4;

/**
 * @brief The gradient laid out for one screen.
 *
 * Its colors are worked out once for each `kShadesPerPixel`th of a pixel of
 * distance from the middle, so a pixel's color is looked up by its distance
 * rather than worked out through sRGB's transfer function, which takes the
 * Pi's time.
 */
class Backdrop {
public:
  /**
   * @brief Works out the gradient's colors for a layout.
   * @param layout Where the gradient's middle is and how far it reaches.
   * @return `true` once they are kept; `false` without the memory for them,
   *         and `At()` gives black then.
   */
  [[nodiscard]] bool Prepare(const Layout &layout);

  /**
   * @brief The gradient's color at a pixel.
   * @param place The pixel's place, any.
   * @return The color, finer than a byte: `kBackdropMiddle` at the middle,
   *         `kBackdropEdge` from the reach out, and between them a blend in
   *         linear light by the distance of the pixel's middle, as sRGB's
   *         transfer function (IEC 61966-2-1) turns each channel into light
   *         and back; black before `Prepare()`.
   */
  [[nodiscard]] av::FineColor At(av::Place place) const;

private:
  /// The colors, the first at the middle and each `kShadesPerPixel`th of a
  /// pixel further out, the last at the reach or beyond; empty at the
  /// start.
  HeapArray<av::FineColor> m_Shades;
  /// The gradient's middle, in columns from the screen's left edge; `0` at
  /// the start.
  double m_fMiddleColumn = 0.0;
  /// Its middle in rows from the top; `0` at the start.
  double m_fMiddleRow = 0.0;
};

}  // namespace prvsly::boot

#endif  // PRVSLY_CORE_BOOT_BOOT_LAYOUT_HPP_
