/**
 * @file list_entry.cpp
 * @brief The BCM2711's display list entry: see `list_entry.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/pi4/list_entry.hpp"

#include "boards/raspberry-pi/display/pi4/regs.hpp"
#include "core/numbers/rounding.hpp"

#include <span>

namespace kms {

namespace {

/// The largest size and x position the entry holds: `8191`, the 13 bits of
/// `hvs::SizeW`. Sizes go into the entry as they are, the x position within
/// the same 13 bits, the y position within its own field.
constexpr unsigned kSizeMax = FieldMax(hvs::SizeW);

// Line buffer memory: RGB with the vertical PPF takes 16 bytes a source
// pixel, rounded up to 128 bytes, in words, aligned to 64 words.
constexpr unsigned kLbmBytesPerPixel = 16;  ///< Bytes a source pixel: `16`.
constexpr unsigned kLbmByteGranule = 128;   ///< A line's bytes are a multiple of this: `128`.
constexpr unsigned kLbmWordAlign = 64;      ///< A plane's words are a multiple of this: `64`.
/// The kernel's planes' line buffers start here: word `32768`, leaving the
/// words below to the firmware's and the `28672` up to `hvs::LbmWords` to
/// the kernel's. It and `hvs::LbmWords` are multiples of `kLbmWordAlign`, so
/// every plane's line buffer starts at one, as the HVS5 needs.
constexpr unsigned kKernelLbmBase = 32768;

/**
 * @brief Whether the entry's fields can hold a plane.
 * @param plane The plane.
 * @return `false` for a plane with a side of `0`, a size or x position over
 *         `8191`, or a y position over `4095`; `true` otherwise.
 */
bool Fits(const Plane &plane) {
  return plane.src_width != 0 && plane.src_height != 0 && plane.width != 0 && plane.height != 0 &&
         plane.src_width <= kSizeMax && plane.src_height <= kSizeMax && plane.width <= kSizeMax &&
         plane.height <= kSizeMax && plane.left <= kSizeMax && plane.top <= FieldMax(hvs::Pos0Y);
}

}  // namespace

unsigned LbmWords(const Plane &plane) {
  if (ScalingFor(plane.src_height, plane.height) != Scaling::Ppf) {
    return 0;
  }
  const unsigned bytes = prvsly::RoundUpToMultiple(plane.src_width * kLbmBytesPerPixel, kLbmByteGranule);
  return prvsly::RoundUpToMultiple(bytes / kWordBytes, kLbmWordAlign);
}

std::optional<unsigned> PlaneLbmBase(unsigned words, const Area &other) {
  MemoryAreas lbm(hvs::LbmWords);
  lbm.Add({.base = 0, .size = kKernelLbmBase});
  return lbm.FindFree(words, std::span(&other, 1));
}

std::optional<DisplayList> BuildList(const Plane &plane, const PlaneMemory &memory) {
  if (!Fits(plane)) {
    return std::nullopt;
  }
  const std::optional<PlaneScaling> scaling = ScalingOf(plane);
  if (!scaling) {
    return std::nullopt;
  }
  DisplayList list;
  list.Add(scaling->Control0() | hvs::CtlAlphaExpand | hvs::CtlRgbExpand);
  list.Add(Put(hvs::Pos0X, plane.left) | Put(hvs::Pos0Y, plane.top));
  list.Add(hvs::Ctl2FixedOpaque);
  if (!scaling->Unity()) {
    list.Add(Put(hvs::SizeW, plane.width) | Put(hvs::SizeH, plane.height));
  }
  list.Add(Put(hvs::SizeW, plane.src_width) | Put(hvs::SizeH, plane.src_height));
  list.Add(hvs::Context);
  list.Add(plane.address);
  list.Add(hvs::Context);
  list.Add(Put(hvs::Pitch, plane.pitch));
  AddScalingWords(list, plane, *scaling, memory, PpfStep::Exact);
  // The size leaves out the end word.
  list.words.at(kControl0Word) |= Put(hvs::CtlSize, static_cast<std::uint32_t>(list.count));
  list.Add(hvs::CtlEnd);
  return list;
}

}  // namespace kms
