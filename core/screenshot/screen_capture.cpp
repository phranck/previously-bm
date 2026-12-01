/**
 * @file screen_capture.cpp
 * @brief A copy of what a display shows: see `screen_capture.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/screenshot/screen_capture.hpp"

#include <cstddef>
#include <optional>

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
  m_bFrameBuffer.store(frame.pixels != nullptr, std::memory_order_release);
}

void ScreenCapture::SetView(const CaptureArea &area) {
  m_Screen.left = area.left;
  m_Screen.top = area.top;
  m_Screen.width = area.width;
  m_Screen.height = area.height;
}

void ScreenCapture::SetReplacement(const prvsly_replacement &replacement) { m_Replacement = replacement; }

void ScreenCapture::Present() {
  if (m_Screen.pixels == nullptr) {
    return;
  }
  const std::optional<Shot *> asked = m_Asked.Pop();
  if (!asked) {
    return;
  }
  Shot &shot = **asked;
  const prvsly_screen shown = prvsly_screen_shown(&m_Screen, &m_Replacement);
  const unsigned size = prvsly_screenshot_ppm_size(shown.width, shown.height);
  if (size == 0) {
    shot.result = CaptureResult::kNoSize;
    shot.length = 0;
  } else if (shot.ppm.Span().size() < size && !shot.ppm.Allocate(size)) {
    shot.result = CaptureResult::kNoMemory;
    shot.length = 0;
  } else {
    const std::span<unsigned char> ppm = shot.ppm.Span();
    shot.length = prvsly_screenshot_ppm(&shown, ppm.data(), static_cast<unsigned>(ppm.size()));
    shot.width = shown.width;
    shot.height = shown.height;
    shot.result = shot.length != 0 ? CaptureResult::kTaken : CaptureResult::kNoFrame;
  }
  static_cast<void>(m_Filled.Push(&shot));  // the one buffer there is always finds its place
}

bool ScreenCapture::Collected() {
  if (!m_bReady && m_bOut && m_Filled.Pop()) {
    m_bOut = false;
    m_bReady = true;
  }
  return m_bReady;
}

Capture ScreenCapture::Take(CaptureWait wait) {
  if (!m_bFrameBuffer.load(std::memory_order_acquire)) {
    return {.result = CaptureResult::kNoFrameBuffer};
  }
  // A call from another task that comes while one waits shares its copy: asking anew here would leave the first waiting for a frame nobody fills any more.
  if (m_nReaders == 0) {
    m_bReady = false;
    // A copy filled for a call that gave up waiting is older than this call, so it goes back to the emulator.
    if (m_bOut && m_Filled.Pop()) {
      m_bOut = false;
    }
    if (!m_bOut) {
      m_bOut = m_Asked.Push(&m_Shot);
    }
  }
  ++m_nReaders;
  for (unsigned waited = 0; !Collected() && waited < kCaptureWaitMs; waited += kCapturePollMs) {
    wait(kCapturePollMs);
  }
  --m_nReaders;
  const bool ready = Collected();
  if (m_nReaders == 0) {
    m_bReady = false;
  }
  // Once collected, the buffer stays the readers' until the next call hands it over again.
  if (!ready) {
    return {.result = CaptureResult::kNoFrame};
  }
  if (m_Shot.result != CaptureResult::kTaken) {
    return {.result = m_Shot.result};
  }
  return {.result = CaptureResult::kTaken, .ppm = std::span<const unsigned char>(m_Shot.ppm.Span().data(), m_Shot.length), .width = m_Shot.width, .height = m_Shot.height};
}

ScreenCapture &TheScreenCapture() {
  static ScreenCapture capture;
  return capture;
}

ScreenCapture &TheCubeCapture() {
  static ScreenCapture capture;
  return capture;
}

}  // namespace prvsly
