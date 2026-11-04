/**
 * @file display_driver.cpp
 * @brief The Pi 4's picture: see `display_driver.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/pi4/display_driver.hpp"

#include <circle/bcm2835.h>

namespace kms {

namespace {

/// The line buffer memory one plane may take, leaving the rest to spare:
/// `28672` words, 28 Ki, of the `61440` there are. `Display::Fits()` refuses
/// a plane that needs more: one scaled vertically from a source over `7168`
/// pixels wide.
constexpr unsigned kLbmWordsMax = 28 * 1024;

}  // namespace

std::optional<Display::Buffers> Display::Allocate(std::size_t words) {
  return AllocateFromHeap({.words = words, .bytes = words * BoardFrames::kPixelBytes});
}

bool Display::Fits(const Plane &plane) const {
  // A trial list, with line buffer memory to spare.
  return LbmWords(plane) <= kLbmWordsMax && BuildList(plane, {}).has_value();
}

Display::Address Display::HvsAddress(std::span<const std::uint32_t> buffer) const {
  return static_cast<Address>(BUS_ADDRESS(ArmAddress(buffer.data())));
}

}  // namespace kms
