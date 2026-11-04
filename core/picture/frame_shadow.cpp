/**
 * @file frame_shadow.cpp
 * @brief Drawing only the changed lines: see `frame_shadow.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/picture/frame_shadow.hpp"

#include "core/picture/rgb565.hpp"

#include <algorithm>
#include <cstddef>

namespace av {

void FrameShadow::Invalidate() { m_Valid.fill(false); }

bool FrameShadow::Fit(const ViewRect &view) {
  const std::size_t pixels = std::size_t{view.width} * view.height;
  if (m_nWidth == view.width && m_nHeight == view.height && !m_Kept.front().Empty()) {
    return true;
  }
  Invalidate();
  m_nWidth = view.width;
  m_nHeight = view.height;
  for (prvsly::HeapArray<std::uint16_t> &kept : m_Kept) {
    if (!kept.Allocate(pixels)) {
      for (prvsly::HeapArray<std::uint16_t> &freed : m_Kept) {
        freed.Reset();
      }
      return false;
    }
  }
  return pixels != 0;
}

std::span<std::uint16_t> FrameShadow::LineOf(std::span<std::uint16_t> kept, unsigned line) const {
  return kept.subspan(std::size_t{line} * m_nWidth, m_nWidth);
}

bool FrameShadow::Shows(unsigned buffer, const SourcePicture &source) {
  const unsigned index = buffer % kBuffers;
  if (!Fit(source.view) || !m_Valid.at(index)) {
    return false;
  }
  for (unsigned line = 0; line < source.view.height; line++) {
    if (!std::ranges::equal(source.ViewLine(line), LineOf(m_Kept.at(index).Span(), line))) {
      return false;
    }
  }
  return true;
}

kms::LineRange FrameShadow::Draw(unsigned buffer, const SourcePicture &source, std::span<std::uint32_t> target,
                                 unsigned pitch) {
  const unsigned index = buffer % kBuffers;
  const bool kept = Fit(source.view);
  const bool known = kept && m_Valid.at(index);
  unsigned first = source.view.height;
  unsigned last = 0;
  bool any = false;
  for (unsigned line = 0; line < source.view.height; line++) {
    const std::span<const std::uint16_t> pixels = source.ViewLine(line);
    if (kept) {
      const std::span<std::uint16_t> seen = LineOf(m_Kept.at(index).Span(), line);
      if (known && std::ranges::equal(pixels, seen)) {
        continue;
      }
      std::ranges::copy(pixels, seen.begin());
    }
    std::ranges::transform(pixels, target.subspan(std::size_t{line} * pitch, source.view.width).begin(),
                           Rgb565ToArgb);
    first = std::min(first, line);
    last = line;
    any = true;
  }
  if (kept) {
    m_Valid.at(index) = true;
  }
  if (!any) {
    return {.first = 0, .count = 0};
  }
  return {.first = first, .count = last - first + 1};
}

}  // namespace av
