/**
 * @file view_layout.cpp
 * @brief Placing the view: see `view_layout.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/picture/view_layout.hpp"

#include "core/numbers/rounding.hpp"
#include "core/settings/settings.h"

#include <algorithm>
#include <cmath>

namespace av {

namespace {

constexpr unsigned kBitsPerByte = 8;      ///< A byte's bits: `8`.
/// `16`: the framebuffer is written in pairs of 8-byte stores
/// (`boards/raspberry-pi/picture/device_memory.hpp`), so a row's width is
/// whole pairs.
constexpr unsigned kStorePairBytes = 16;
/// `8`: each store is 8 bytes, so a row starts on 8 bytes.
constexpr unsigned kStoreBytes = 8;
/// `0.5`, added before the width is cut to whole pixels, so it rounds to
/// the nearest pixel.
constexpr double kHalfPixel = 0.5;

}  // namespace

Alignment FramebufferAlignment(unsigned depth_bits) {
  const unsigned bytes = std::max(depth_bits / kBitsPerByte, 1U);
  return {.width = kStorePairBytes / bytes, .left = kStoreBytes / bytes};
}

Placement PlaceView(const kms::Size &screen, const ViewRequest &request, const Alignment &alignment) {
  const double aspect = std::isfinite(request.aspect) && request.aspect > 0.0 ? request.aspect : kSquareAspect;
  const double scale = prvsly_scale(request.scale);
  // The tallest picture the screen takes at the aspect, its height or its
  // width filled.
  const auto fit_lines = static_cast<unsigned>(std::min(screen.height * scale, screen.width * scale / aspect));
  unsigned height = fit_lines;
  if (request.fit == PictureFit::WholeMultiples && request.view_height != 0) {
    // A screen too small for the view takes it shrunk to fit.
    const unsigned multiple = fit_lines / request.view_height;
    if (multiple != 0) {
      height = multiple * request.view_height;
    }
  }
  height = std::clamp(height, 1U, std::max(screen.height, 1U));
  Placement placement;
  placement.whole_multiple = request.view_height != 0 && height % request.view_height == 0;
  auto width = static_cast<unsigned>(height * aspect + kHalfPixel);
  width = prvsly::RoundDownToMultiple(std::min(width, screen.width), alignment.width);
  if (width == 0) {
    width = alignment.width;
  }
  placement.width = width;
  placement.height = height;
  placement.left = prvsly::RoundDownToMultiple((screen.width - std::min(width, screen.width)) / 2, alignment.left);
  placement.top = (screen.height - height) / 2;
  return placement;
}

Bordered BorderPicture(const kms::Size &screen, const kms::Size &picture) {
  if (picture.width == 0 || picture.height == 0) {
    return {.size = picture};
  }
  const unsigned multiple = std::max(1U, std::min(screen.width / picture.width, screen.height / picture.height));
  const kms::Size size = {.width = std::max(picture.width, screen.width / multiple),
                          .height = std::max(picture.height, screen.height / multiple)};
  return {.size = size, .left = (size.width - picture.width) / 2, .top = (size.height - picture.height) / 2};
}

}  // namespace av
