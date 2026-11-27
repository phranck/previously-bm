/**
 * @file recording_bytes.cpp
 * @brief A stopped recording as the bytes a download hands over: see `recording_bytes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/profiler/recording_bytes.hpp"

#include <algorithm>

namespace prvsly::profiler {

bool RecordingBytes::Assign(const Header &header, std::span<const HeldRuns> cores) {
  m_nHeader = 0;
  m_nRuns = 0;
  m_nSize = 0;
  if (cores.size() > kCoresMax || header.marks.size() > kMarksMax || header.cores.size() != cores.size()) {
    return false;
  }
  std::size_t words = 0;
  auto figures = header.cores.begin();
  std::size_t place = 0;
  for (const HeldRuns &core : cores) {
    std::size_t held = 0;
    for (const std::span<const std::uint32_t> run : core) {
      m_Runs.at(place) = run;
      ++place;
      held += run.size();
    }
    if (held != figures->words_held) {
      return false;
    }
    ++figures;
    words += held;
  }
  m_nHeader = WriteHeader(header, m_Header);
  m_nRuns = cores.size() * kHeldRuns;
  m_nSize = m_nHeader + words * sizeof(std::uint32_t);
  return true;
}

std::size_t RecordingBytes::Read(std::size_t offset, std::span<char> out) const {
  std::size_t skip = offset;
  std::size_t written = 0;
  // Copies what a part of the recording has for the piece: nothing while the piece starts after it or is full.
  const auto take = [&skip, &written, out](std::span<const std::byte> part) {
    if (skip >= part.size()) {
      skip -= part.size();
      return;
    }
    const std::span<const std::byte> rest = part.subspan(skip);
    skip = 0;
    const std::span<char> room = out.subspan(written);
    const std::size_t count = std::min(rest.size(), room.size());
    std::ranges::transform(rest.first(count), room.begin(), [](std::byte byte) { return std::to_integer<char>(byte); });
    written += count;
  };
  take(std::span<const std::byte>(m_Header).first(m_nHeader));
  for (const std::span<const std::uint32_t> run : std::span(m_Runs).first(m_nRuns)) {
    take(std::as_bytes(run));
  }
  return written;
}

}  // namespace prvsly::profiler
