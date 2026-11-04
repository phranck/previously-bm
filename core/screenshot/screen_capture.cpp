/**
 * @file screen_capture.cpp
 * @brief A copy of what a display shows: see `screen_capture.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/screenshot/screen_capture.hpp"

#include <cstddef>

namespace prvsly {

std::span<const unsigned char> Capture::Pixels() const {
  if (result != CaptureResult::kTaken) {
    return {};
  }
  const std::size_t pixel_bytes = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * PRVSLY_PPM_BYTES_PER_PIXEL;
  return pixel_bytes <= ppm.size() ? ppm.last(pixel_bytes) : std::span<const unsigned char>{};
}

void ScreenCapture::SetFrameBuffer(const CaptureFrameBuffer &frame) {
  m_Screen.pixels = frame.pixels;
  m_Screen.pitch = frame.pitch_bytes / static_cast<int>(sizeof(std::uint16_t));
  m_Screen.rows = frame.rows;
}

void ScreenCapture::SetView(const CaptureArea &area) {
  m_Screen.left = area.left;
  m_Screen.top = area.top;
  m_Screen.width = area.width;
  m_Screen.height = area.height;
}

void ScreenCapture::SetReplacement(const prvsly_replacement &replacement) { m_Replacement = replacement; }

void ScreenCapture::Present() {
  if (!m_bRequested || m_bReady || m_Screen.pixels == nullptr) {
    return;
  }
  const prvsly_screen shown = prvsly_screen_shown(&m_Screen, &m_Replacement);
  m_nShotLength = prvsly_screenshot_ppm(&shown, m_Shot.data(), static_cast<unsigned>(m_Shot.size()));
  m_nShotWidth = shown.width;
  m_nShotHeight = shown.height;
  m_bReady = true;
}

Capture ScreenCapture::Take(CaptureWait wait) {
  if (m_Screen.pixels == nullptr) {
    return {.result = CaptureResult::kNoFrameBuffer};
  }
  const prvsly_screen shown = prvsly_screen_shown(&m_Screen, &m_Replacement);
  const unsigned size = prvsly_screenshot_ppm_size(shown.width, shown.height);
  if (size == 0) {
    return {.result = CaptureResult::kNoSize};
  }
  if (m_Shot.size() < size) {
    m_Shot.resize(size);
  }
  // A call from another task that comes while one waits shares its copy: resetting the copy here would leave the first waiting for a frame nobody asks for any more.
  if (m_nReaders == 0) {
    m_bReady = false;
  }
  ++m_nReaders;
  m_bRequested = true;
  for (unsigned waited = 0; !m_bReady && waited < kCaptureWaitMs; waited += kCapturePollMs) {
    wait(kCapturePollMs);
  }
  --m_nReaders;
  const bool copied = m_bReady && m_nShotLength != 0;
  if (m_nReaders == 0) {
    m_bRequested = false;
    m_bReady = false;
  }
  if (!copied) {
    return {.result = CaptureResult::kNoFrame};
  }
  return {.result = CaptureResult::kTaken, .ppm = std::span<const unsigned char>(m_Shot.data(), m_nShotLength), .width = m_nShotWidth, .height = m_nShotHeight};
}

ScreenCapture &TheScreenCapture() {
  static ScreenCapture capture;
  return capture;
}

}  // namespace prvsly
