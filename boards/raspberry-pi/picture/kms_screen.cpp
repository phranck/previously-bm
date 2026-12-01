/**
 * @file kms_screen.cpp
 * @brief The picture on the direct display driver: see `kms_screen.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/picture/kms_screen.hpp"

namespace av {

bool KmsScreen::Attach(std::span<std::uint32_t> framebuffer, unsigned pitch_bytes, std::optional<unsigned> only,
                       const kms::ModeRequest &request) {
  m_Display.SetFramebuffer(framebuffer, pitch_bytes);
  return m_Display.Attach(only, request);
}

bool KmsScreen::ShowPicture(const kms::PictureLayout &layout) {
  // New buffers, or the picture somewhere else: drawn whole again.
  m_Shadow.Invalidate();
  return m_Display.SetPicture(layout);
}

bool KmsScreen::ShowsView(const SourcePicture &source) {
  // The buffer not drawn next is the one on the screen.
  return m_Shadow.Shows(m_Display.BackBuffer() ^ 1U, source);
}

void KmsScreen::PresentView(const SourcePicture &source) {
  const kms::FrameTarget target = m_Display.BeginFrame();
  if (target.pixels.empty()) {
    return;
  }
  // Only the lines drawn go from the cache to memory (none: the other
  // buffer is just shown again).
  const kms::LineRange drawn = m_Shadow.Draw(m_Display.BackBuffer(), source, target.pixels, target.pitch);
  m_Display.EndFrame(drawn);
}

RateMatch KmsScreen::MatchRate(const kms::ModeRequest &request) {
  const kms::Size before = Size();
  RateMatch match;
  match.changed = m_Display.MatchRate(request);
  const kms::Size after = Size();
  match.resized = after.width != before.width || after.height != before.height;
  return match;
}

void KmsScreen::Blank() {
  m_Shadow.Invalidate();
  m_Display.Blank();
}

}  // namespace av
