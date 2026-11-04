/**
 * @file sim_picture.cpp
 * @brief The desktop simulator's picture: see `sim_picture.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/picture/sim_picture.hpp"

#include "core/screenshot/screenshot.h"

#include <cstddef>
#include <fstream>

namespace prvsly::desktop {

bool SimPicture::Open(int width, int height) {
  if (width <= 0 || height <= 0 ||
      !m_Pixels.Allocate(static_cast<std::size_t>(width) * static_cast<std::size_t>(height))) {
    return false;
  }
  m_Pixels.Fill(0);
  m_nWidth = width;
  m_nHeight = height;
  return true;
}

prvsly_screen SimPicture::Screen() const {
  const prvsly_screen frame = {.pixels = m_Pixels.Span().data(),
                               .pitch = m_nWidth,
                               .rows = m_nHeight,
                               .left = m_View.left,
                               .top = m_View.top,
                               .width = m_View.width,
                               .height = m_View.height};
  return prvsly_screen_shown(&frame, &m_Replacement);
}

const std::uint16_t *SimPicture::Shown() const {
  const prvsly_screen screen = Screen();
  if (prvsly_screenshot_area_fits(screen.pitch, screen.rows, screen.left, screen.top, screen.width, screen.height) == 0) {
    return nullptr;
  }
  const std::span<const std::uint16_t> pixels{screen.pixels,
                                              static_cast<std::size_t>(screen.pitch) * static_cast<std::size_t>(screen.rows)};
  const std::size_t first =
      (static_cast<std::size_t>(screen.top) * static_cast<std::size_t>(screen.pitch)) + static_cast<std::size_t>(screen.left);
  return pixels.subspan(first).data();
}

bool SimPicture::SaveScreenshot(const char *path) const {
  const prvsly_screen screen = Screen();
  const unsigned size = prvsly_screenshot_ppm_size(screen.width, screen.height);
  if (size == 0) {
    return false;
  }
  HeapArray<unsigned char> image;
  if (!image.Allocate(size)) {
    return false;
  }
  const unsigned length = prvsly_screenshot_ppm(&screen, image.Span().data(), size);
  if (length == 0) {
    return false;
  }
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): an ofstream writes chars, the PPM is bytes
  file.write(reinterpret_cast<const char *>(image.Span().data()), static_cast<std::streamsize>(length));
  file.close();
  return !file.fail();
}

}  // namespace prvsly::desktop
