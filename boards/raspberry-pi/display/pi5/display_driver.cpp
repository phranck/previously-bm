/**
 * @file display_driver.cpp
 * @brief The Pi 5's picture: see `display_driver.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/pi5/display_driver.hpp"

#include "boards/raspberry-pi/display/log_source.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "core/numbers/rounding.hpp"

#include <iterator>
#include <optional>

namespace kms {

namespace {

/// The buffers start 4 KB apart: `4096` bytes, each buffer's bytes rounded
/// up to it, in the framebuffer and on the heap alike. Two of them have to
/// fit the framebuffer.
constexpr std::size_t kBufferAlignBytes = 4096;
/// Addresses in the log, in as many hexadecimal digits as they take: at
/// least `1`.
constexpr unsigned kAddressDigits = 1;

/**
 * @brief How the board's HVS reads the pictures' memory, from the first
 *        output whose firmware's plane told it (`prvsly::LearnReach()`).
 *
 * One HVS serves both outputs, so every `Display` shares it. Displays attach
 * one at a time: on core 0 at start up (`Pi4Video::Initialize()`), then on
 * core 1 (`Pi4Video::TakeDisplays()`).
 *
 * @return The board's reach; `std::nullopt` until an output told it.
 */
std::optional<prvsly::HvsReach> &BoardReach() {
  static std::optional<prvsly::HvsReach> reach;
  return reach;
}

}  // namespace

void Display::Attached() {
  const Hvs &hvs = BoardHvs();
  const std::span<std::uint32_t> framebuffer = Framebuffer();
  const std::uint64_t firmware = hvs.FirmwareAddress();
  const std::uint64_t arm = framebuffer.empty() ? 0 : ArmAddress(framebuffer.data());
  m_Reach = prvsly::LearnReach(BoardReach(), {.plane_address = firmware,
                                              .framebuffer_address = arm,
                                              .pitches_agree = hvs.FirmwarePitch() == FramebufferPitch()});
  m_bAttachedOnce = true;
  prvsly::LogLine(kLogSource, LogNotice)
      << "HVS stepping " << (hvs.SteppingD() ? 'D' : 'C') << ", framebuffer at "
      << prvsly::Hex{.value = arm, .digits = kAddressDigits} << " (pitch " << FramebufferPitch()
      << "), the firmware's plane at " << prvsly::Hex{.value = firmware, .digits = kAddressDigits} << " (pitch "
      << hvs.FirmwarePitch() << "): "
      << (m_Reach.through_framebuffer ? "pictures in the framebuffer" : "pictures in memory");
}

std::optional<Display::Buffers> Display::Allocate(std::size_t words) {
  // 4 KB apart, in the framebuffer or the heap.
  const std::size_t bytes = prvsly::RoundUpToMultiple(words * BoardFrames::kPixelBytes, kBufferAlignBytes);
  if (!m_Reach.through_framebuffer) {
    return AllocateFromHeap({.words = words, .bytes = bytes});
  }
  const std::span<std::uint32_t> framebuffer = Framebuffer();
  if (BoardFrames::kBuffers * bytes > framebuffer.size_bytes()) {
    return std::nullopt;
  }
  Buffers buffers{};
  for (std::size_t index = 0; index < BoardFrames::kBuffers; index++) {
    buffers.at(index) = framebuffer.subspan(index * bytes / BoardFrames::kPixelBytes, words);
  }
  return buffers;
}

bool Display::Fits(const Plane &plane) const {
  // A trial list.
  return BuildList(plane, PlaneMemory{}, BoardHvs().SteppingD()).has_value();
}

Display::Address Display::HvsAddress(std::span<const std::uint32_t> buffer) const {
  if (m_Reach.through_framebuffer) {
    const auto words = static_cast<std::uint64_t>(
        std::distance(static_cast<const std::uint32_t *>(Framebuffer().data()), buffer.data()));
    return m_Reach.framebuffer_address + words * BoardFrames::kPixelBytes;
  }
  return ArmAddress(buffer.data());
}

}  // namespace kms
