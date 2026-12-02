/**
 * @file second_screen.cpp
 * @brief The second display on the other HDMI output: see
 *        `second_screen.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/picture/second_screen.hpp"

#include "boards/raspberry-pi/log/log.hpp"
#include "boards/raspberry-pi/picture/log_source.hpp"
#include "core/picture/take_port.hpp"
#include "core/picture/view_layout.hpp"

#include <cstddef>
#include <span>
#include <utility>

namespace av {

bool SecondScreen::Open(int width, int height, std::uint16_t **pixels, int *pitch) {
  if (width <= 0 || height <= 0) {
    return false;
  }
  const auto columns = static_cast<unsigned>(width);
  const auto lines = static_cast<unsigned>(height);
  if (!m_Source.Allocate(std::size_t{columns} * lines)) {
    m_nWidth = 0;
    m_nHeight = 0;
    return false;
  }
  m_nWidth = columns;
  m_nHeight = lines;
  m_Source.Fill(0);
  *pixels = m_Source.Span().data();
  *pitch = width * static_cast<int>(sizeof(std::uint16_t));
  return true;
}

SourcePicture SecondScreen::Source() const {
  return {.pixels = m_Source.Span(),
          .pitch = m_nWidth,
          .view = {.left = 0, .top = 0, .width = m_nWidth, .height = m_nHeight}};
}

bool SecondScreen::Show(KmsScreen &console, unsigned port, const std::optional<kms::ModeRequest> &request,
                        double scale) {
  Release();
  if (!Opened()) {
    return false;
  }
  auto screen = std::make_unique<KmsScreen>();
  // Paired before it is taken over, so its memory goes clear of the
  // console's.
  console.PairWith(*screen);
  const bool taken = prvsly::TakePort(
      [&] {
        // Its buffers come from the heap: the framebuffer is the console's.
        if (!screen->Attach({}, 0, port, request.value_or(kms::kStartingRequest))) {
          prvsly::LogLine(kLogSource, LogWarning) << "Second display: HDMI" << port << " can't be taken";
          return false;
        }
        m_Kms = std::move(screen);
        return true;
      },
      [&] {
        if (request) {
          static_cast<void>(m_Kms->MatchRate(*request));
        }
      },
      [&] { return LayOut(scale); });
  if (!taken) {
    return false;
  }
  prvsly::LogLine(kLogSource, LogNotice) << "Second display on HDMI" << port;
  return true;
}

bool SecondScreen::LayOut(double scale) {
  if (!m_Kms) {
    return false;
  }
  const Placement placement =
      PlaceView(m_Kms->Size(),
                {.view_height = m_nHeight,
                 .aspect = static_cast<double>(m_nWidth) / m_nHeight,
                 .scale = scale,
                 .fit = PictureFit::Fill},
                kHvsAlignment);
  // Sharp at a whole multiple of the display's height, smooth at any other,
  // as the console's picture.
  if (!m_Kms->ShowPicture({.source = {.width = m_nWidth, .height = m_nHeight},
                           .left = placement.left,
                           .top = placement.top,
                           .shown = {.width = placement.width, .height = placement.height},
                           .nearest = placement.whole_multiple})) {
    prvsly::LogLine(kLogSource, LogWarning) << "Second display: can't show it on HDMI" << m_Kms->Port();
    Release();
    return false;
  }
  return true;
}

void SecondScreen::MatchRate(const kms::ModeRequest &request, double scale) {
  if (!m_Kms) {
    return;
  }
  if (m_Kms->MatchRate(request).resized) {
    static_cast<void>(LayOut(scale));
  }
}

void SecondScreen::Present() {
  if (!m_Kms || !m_Kms->CanPresent()) {
    return;
  }
  const SourcePicture source = Source();
  if (m_Kms->ShowsView(source)) {
    return;
  }
  m_Kms->PresentView(source);
}

void SecondScreen::Blank() {
  if (m_Kms) {
    m_Kms->Blank();
  }
}

void SecondScreen::Release() {
  if (m_Kms) {
    m_Kms->Release();
    m_Kms.reset();
  }
}

}  // namespace av
