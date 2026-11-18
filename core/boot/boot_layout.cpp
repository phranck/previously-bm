/**
 * @file boot_layout.cpp
 * @brief Where the boot screen's parts stand: see `boot_layout.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/boot/boot_layout.hpp"

#include "core/memory/span_at.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::boot {

namespace {

/// Half of a side, which centers a part on it, and the way from a pixel's
/// edge to its middle: `0.5`.
constexpr double kHalf = 0.5;
/// Where red starts in a color written `0xRRGGBB`: bit `16`.
constexpr unsigned kRedShift = 16;
/// Where green starts: bit `8`. Blue's is bit `0`.
constexpr unsigned kGreenShift = 8;
/// One channel of such a color, in its low bits: `0xFF`.
constexpr std::uint32_t kChannelMask = 0xFFU;
/// A fine channel's units per whole byte value: `256` (`av::kFineBits`).
constexpr double kFineUnit = static_cast<double>(std::uint32_t{1} << av::kFineBits);
/// A byte's largest value: `255`, a channel at full.
constexpr double kByteMax = 255.0;
/// sRGB's transfer function (IEC 61966-2-1): below `0.04045` an encoded
/// channel is light divided by `12.92`, a straight line.
constexpr double kSrgbEncodedKnee = 0.04045;
/// The light the line ends at: `0.0031308`.
constexpr double kSrgbLightKnee = 0.0031308;
/// The line's slope: `12.92`.
constexpr double kSrgbSlope = 12.92;
/// Above the knee, the curve's offset: `0.055`.
constexpr double kSrgbOffset = 0.055;
/// Its scale: `1.055`, one plus the offset.
constexpr double kSrgbScale = 1.0 + kSrgbOffset;
/// Its exponent: `2.4`.
constexpr double kSrgbExponent = 2.4;

/**
 * @brief The side of the square a device's photo is fitted into at
 *        `kSetRows`.
 * @param device The device.
 * @return `kStationSide` for the station, `kCubeSide` for the cube.
 */
int SetSideOf(Device device) { return device == Device::Station ? kStationSide : kCubeSide; }

/**
 * @brief A photo fitted into a square with its shape kept.
 * @param photo Its size, both sides from `1` up.
 * @param side The square's side, from `1` up.
 * @return The size it is drawn at: its longer side @p side, its shorter one
 *         in proportion, rounded and never below `1`.
 */
Size Fitted(Size photo, int side) {
  const auto proportion = [side](int shorter, int longer) {
    return std::max(1, static_cast<int>(std::lround(static_cast<double>(side) * static_cast<double>(shorter) / static_cast<double>(longer))));
  };
  if (photo.width >= photo.height) {
    return {.width = side, .height = proportion(photo.height, photo.width)};
  }
  return {.width = proportion(photo.width, photo.height), .height = side};
}

/**
 * @brief Where a part of a length starts so that its middle stands at a place.
 * @param middle The place.
 * @param length The part's length.
 * @return The first pixel, half a pixel rounding away from `0`.
 */
int StartAround(double middle, int length) { return static_cast<int>(std::lround(middle - (static_cast<double>(length) * kHalf))); }

/**
 * @brief The light an sRGB channel stands for.
 * @param encoded The channel, `0` to `1`.
 * @return Its light, `0` to `1`.
 */
double LightOf(double encoded) {
  return encoded <= kSrgbEncodedKnee ? encoded / kSrgbSlope : std::pow((encoded + kSrgbOffset) / kSrgbScale, kSrgbExponent);
}

/**
 * @brief The sRGB channel that stands for a light.
 * @param light The light, `0` to `1`.
 * @return The channel, `0` to `1`.
 */
double EncodedOf(double light) {
  return light <= kSrgbLightKnee ? light * kSrgbSlope : (kSrgbScale * std::pow(light, 1.0 / kSrgbExponent)) - kSrgbOffset;
}

/**
 * @brief The gradient's color a share of the way out.
 * @param share How far out, `0` at the middle to `1` at the reach.
 * @return The color: each channel of the two ends turned into light, blended
 *         by @p share, and turned back into sRGB, as a byte's value times
 *         `256`.
 */
av::FineColor ShadeAt(double share) {
  /// One channel, given where it starts in a color written `0xRRGGBB`.
  const auto channel = [share](unsigned shift) {
    const double middle = LightOf(static_cast<double>((kBackdropMiddle >> shift) & kChannelMask) / kByteMax);
    const double edge = LightOf(static_cast<double>((kBackdropEdge >> shift) & kChannelMask) / kByteMax);
    return static_cast<std::uint16_t>(std::lround(EncodedOf(middle + ((edge - middle) * share)) * kByteMax * kFineUnit));
  };
  return {.red = channel(kRedShift), .green = channel(kGreenShift), .blue = channel(0)};
}

}  // namespace

Device DeviceOf(next::Model model) { return model == next::Model::Station ? Device::Station : Device::Cube; }

Layout LayOut(Size screen, Device device, Size photo, Size wordmark) {
  if (screen.width < 1 || screen.height < 1 || photo.width < 1 || photo.height < 1) {
    return {};
  }
  const int side = std::max(
      1, static_cast<int>(std::lround(static_cast<double>(SetSideOf(device)) * static_cast<double>(screen.height) / static_cast<double>(kSetRows))));
  const Size drawn = Fitted(photo, side);
  Layout layout;
  layout.middle_column = static_cast<double>(screen.width) * kHalf;
  layout.middle_row = static_cast<double>(screen.height) * kDeviceMiddle;
  layout.device = {.left = StartAround(layout.middle_column, drawn.width),
                   .top = StartAround(layout.middle_row, drawn.height),
                   .width = drawn.width,
                   .height = drawn.height};
  layout.wordmark_scale = std::max(1, screen.height / kWordmarkRows);
  if (wordmark.width >= 1 && wordmark.height >= 1) {
    const int width = wordmark.width * layout.wordmark_scale;
    layout.wordmark = {.left = StartAround(layout.middle_column, width),
                       .top = layout.device.top + layout.device.height + (kWordmarkGap * layout.wordmark_scale),
                       .width = width,
                       .height = wordmark.height * layout.wordmark_scale};
  }
  layout.reach = static_cast<double>(kBackdropReach) * static_cast<double>(screen.height) / static_cast<double>(kSetRows);
  return layout;
}

bool Backdrop::Prepare(const Layout &layout) {
  m_fMiddleColumn = layout.middle_column;
  m_fMiddleRow = layout.middle_row;
  const double reach = std::max(0.0, layout.reach);
  const auto steps = static_cast<std::size_t>(std::ceil(reach * kShadesPerPixel)) + 1;
  if (!m_Shades.Allocate(steps)) {
    return false;
  }
  const std::span<av::FineColor> shades = m_Shades.Span();
  for (std::size_t step = 0; step < steps; ++step) {
    const double distance = static_cast<double>(step) / kShadesPerPixel;
    prvsly::At(shades, step) = ShadeAt(reach > 0.0 ? std::min(1.0, distance / reach) : 1.0);
  }
  return true;
}

av::FineColor Backdrop::At(av::Place place) const {
  const std::span<const av::FineColor> shades = m_Shades.Span();
  if (shades.empty()) {
    return {};
  }
  const double across = static_cast<double>(place.column) + kHalf - m_fMiddleColumn;
  const double down = static_cast<double>(place.row) + kHalf - m_fMiddleRow;
  const double steps = std::sqrt((across * across) + (down * down)) * kShadesPerPixel;
  const auto last = static_cast<double>(shades.size() - 1);
  return prvsly::At(shades, static_cast<std::size_t>(std::lround(std::min(steps, last))));
}

}  // namespace prvsly::boot
