/**
 * @file next_folder.cpp
 * @brief A folder on the card as Insert Disk... lists it: see
 *        `next_folder.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_folder.hpp"

#include "core/memory/span_at.hpp"
#include "core/text/any_case.hpp"

#include <algorithm>
#include <numeric>

namespace prvsly::next {

namespace {

/// A ROM file's extension: `".bin"`, in any case.
constexpr std::string_view kRomExtension = ".bin";
/// Another: `".rom"`, in any case.
constexpr std::string_view kRomExtensionToo = ".rom";
/// The prefix of a NeXTdimension ROM's name: `"ND_"`, in any case, as Previous's `ND_step1_v43.BIN`.
constexpr std::string_view kDimensionRomPrefix = "ND_";

}  // namespace

bool IsRomName(std::string_view name) { return EndsAnyCase(name, kRomExtension) || EndsAnyCase(name, kRomExtensionToo); }

bool IsDimensionRomName(std::string_view name) {
  return name.size() >= kDimensionRomPrefix.size() && EqualAnyCase(name.substr(0, kDimensionRomPrefix.size()), kDimensionRomPrefix);
}

void CardFolder::Clear() {
  m_nTextUsed = 0;
  m_nRows = 0;
  m_bComplete = true;
}

bool CardFolder::Add(std::string_view name, bool folder, std::string_view note) {
  if (name.empty()) {
    return false;
  }
  if (m_nRows == kFolderRows || name.size() > m_Text.size() - m_nTextUsed) {
    m_bComplete = false;
    return false;
  }
  const std::span<char> room = std::span{m_Text}.subspan(m_nTextUsed, name.size());
  std::ranges::copy(name, room.begin());
  m_nTextUsed += name.size();
  At(std::span{m_Names}, m_nRows) = {room.data(), room.size()};
  At(std::span{m_Folders}, m_nRows) = folder;
  At(std::span{m_Notes}, m_nRows) = note;
  ++m_nRows;
  return true;
}

void CardFolder::Sort() {
  std::array<std::size_t, kFolderRows> order{};
  const std::span<std::size_t> rows = std::span{order}.first(m_nRows);
  std::iota(rows.begin(), rows.end(), std::size_t{0});
  const std::span<const std::string_view> names = Names();
  const std::span<const bool> folders = Folders();
  std::ranges::sort(rows, [&](std::size_t one, std::size_t other) {
    if (At(folders, one) != At(folders, other)) {
      return At(folders, one);
    }
    const std::string_view first = At(names, one);
    const std::string_view second = At(names, other);
    // Two names the same in any case stand in the order of their bytes, so
    // the order never depends on the card's.
    return BeforeAnyCase(first, second) || (!BeforeAnyCase(second, first) && first < second);
  });
  const std::array<std::string_view, kFolderRows> unsorted_names = m_Names;
  const std::array<bool, kFolderRows> unsorted_folders = m_Folders;
  const std::array<std::string_view, kFolderRows> unsorted_notes = m_Notes;
  for (std::size_t row = 0; row < rows.size(); ++row) {
    At(std::span{m_Names}, row) = At(std::span{unsorted_names}, At(rows, row));
    At(std::span{m_Folders}, row) = At(std::span{unsorted_folders}, At(rows, row));
    At(std::span{m_Notes}, row) = At(std::span{unsorted_notes}, At(rows, row));
  }
}

std::optional<std::size_t> CardFolder::Find(std::string_view name) const {
  const std::span<const std::string_view> names = Names();
  const auto found = std::ranges::find(names, name);
  if (found == names.end()) {
    return std::nullopt;
  }
  return static_cast<std::size_t>(found - names.begin());
}

}  // namespace prvsly::next
