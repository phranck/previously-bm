/**
 * @file next_browser.cpp
 * @brief The state of Insert Disk...'s browser: see `next_browser.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_browser.hpp"

#include "core/memory/span_at.hpp"

#include <algorithm>
#include <array>

namespace prvsly::next {

namespace {

/// The first column's title: `"/"`, the card's root.
constexpr std::string_view kRootTitle = "/";
/// The columns in view at once: `2`, as the Open panel shows.
constexpr std::size_t kInView = 2;

/// What a column that is not there holds: nothing.
const CardFolder kNoFolder;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): constant once built, see above

}  // namespace

void CardBrowser::SetRowsInView(std::size_t rows) {
  m_nRowsInView = std::max<std::size_t>(rows, 1);
  Follow();
}

void CardBrowser::Open() { Open(m_bRemembered ? std::string_view{m_Last.data()} : kDisksFolder); }

void CardBrowser::Open(std::string_view folder) {
  for (RowChoice &rows : m_Rows) {
    rows.Clear();
  }
  m_nColumns = 1;
  Read("", At(std::span{m_Folders}, 0));
  std::string_view rest = folder;
  std::size_t column = 0;
  while (!rest.empty() && column + 1 < kBrowserDepth) {
    const std::size_t end = rest.find(kPathSeparator);
    const std::string_view name = rest.substr(0, end);
    rest = end == std::string_view::npos ? std::string_view{} : rest.substr(end + 1);
    if (name.empty()) {
      continue;
    }
    const CardFolder &shown = At(std::span{m_Folders}, column);
    const std::optional<std::size_t> row = shown.Find(name);
    if (!row || !At(shown.Folders(), *row)) {
      break;
    }
    At(std::span{m_Rows}, column).Pick(*row, ListOf(column));
    OpenBeside(column);
    ++column;
  }
  m_nActive = m_nColumns - 1;
  Follow();
}

void CardBrowser::Read(std::string_view folder, CardFolder &out) const {
  if (m_Read == nullptr || !m_Read(folder, out)) {
    out.Clear();
  }
}

void CardBrowser::Remember() {
  if (FolderPath(m_nActive, m_Last)) {
    m_bRemembered = true;
  }
}

bool CardBrowser::Go(Move move) {
  const std::optional<std::size_t> chosen = Chosen(m_nActive);
  switch (move) {
    case Move::Up:
    case Move::Down: {
      const std::optional<std::size_t> target = At(std::span{m_Rows}, m_nActive).Toward(move, Folder(m_nActive).Names().size());
      return target && Choose(m_nActive, *target);
    }
    case Move::Right: {
      if (!chosen || !At(Folder(m_nActive).Folders(), *chosen) || m_nActive + 1 >= m_nColumns) {
        return false;
      }
      ++m_nActive;
      if (Folder(m_nActive).Names().empty()) {
        Follow();
        return true;
      }
      return Choose(m_nActive, 0);
    }
    case Move::Left:
      if (m_nActive == 0) {
        return false;
      }
      At(std::span{m_Rows}, m_nActive).Clear();
      m_nColumns = m_nActive + 1;
      --m_nActive;
      Follow();
      return true;
  }
  return false;
}

bool CardBrowser::Choose(std::size_t column, std::size_t row) {
  if (column >= m_nColumns || row >= Folder(column).Names().size()) {
    return false;
  }
  At(std::span{m_Rows}, column).Pick(row, ListOf(column));
  for (RowChoice &later : std::span{m_Rows}.subspan(column + 1)) {
    later.Clear();
  }
  m_nColumns = column + 1;
  m_nActive = column;
  if (At(Folder(column).Folders(), row) && column + 1 < kBrowserDepth) {
    OpenBeside(column);
  }
  Follow();
  return true;
}

bool CardBrowser::ScrollRows(std::size_t column, Move move) {
  if (column >= m_nColumns || (move != Move::Up && move != Move::Down)) {
    return false;
  }
  return At(std::span{m_Rows}, column).Scroll(move, ListOf(column));
}

bool CardBrowser::ScrollView(Move move) {
  const std::size_t last = m_nColumns >= kInView ? m_nColumns - kInView : 0;
  if (move != Move::Left && move != Move::Right) {
    return false;
  }
  const std::size_t kept = move == Move::Left ? (m_nFirst > 0 ? m_nFirst - 1 : 0) : std::min(m_nFirst + 1, last);
  const bool moved = kept != m_nFirst;
  m_nFirst = kept;
  return moved;
}

const CardFolder &CardBrowser::Folder(std::size_t column) const {
  return column < m_nColumns ? At(std::span{m_Folders}, column) : kNoFolder;
}

std::optional<std::size_t> CardBrowser::Chosen(std::size_t column) const {
  return column < m_nColumns ? At(std::span{m_Rows}, column).Chosen() : std::nullopt;
}

std::size_t CardBrowser::Top(std::size_t column) const { return column < m_nColumns ? At(std::span{m_Rows}, column).Top() : 0; }

std::string_view CardBrowser::Title(std::size_t column) const {
  if (column == 0) {
    return kRootTitle;
  }
  if (column >= m_nColumns) {
    return {};
  }
  const std::optional<std::size_t> parent = Chosen(column - 1);
  return parent ? At(Folder(column - 1).Names(), *parent) : std::string_view{};
}

bool CardBrowser::ImageChosen() const {
  const std::optional<std::size_t> chosen = Chosen(m_nActive);
  return chosen && !At(Folder(m_nActive).Folders(), *chosen);
}

bool CardBrowser::ImagePath(std::span<char> out) const {
  if (!ImageChosen()) {
    return false;
  }
  std::array<char, kCardPathBytes> path{};
  const std::optional<std::size_t> folder = FolderPath(m_nActive, path);
  if (!folder) {
    return false;
  }
  const std::optional<std::size_t> chosen = Chosen(m_nActive);
  if (!chosen) {
    return false;
  }
  const std::string_view name = At(Folder(m_nActive).Names(), *chosen);
  const std::size_t separator = *folder == 0 ? 0 : 1;
  if (*folder + separator + name.size() >= out.size()) {
    return false;
  }
  auto end = std::ranges::copy(std::string_view{path.data(), *folder}, out.begin()).out;
  if (separator != 0) {
    *end++ = kPathSeparator;
  }
  end = std::ranges::copy(name, end).out;
  *end = '\0';
  return true;
}

std::optional<std::size_t> CardBrowser::FolderPath(std::size_t column, std::span<char> out) const {
  std::size_t length = 0;
  for (std::size_t at = 0; at < column; ++at) {
    const std::optional<std::size_t> row = Chosen(at);
    if (!row) {
      break;
    }
    const std::string_view name = At(Folder(at).Names(), *row);
    const std::size_t separator = length == 0 ? 0 : 1;
    if (length + separator + name.size() >= out.size()) {
      return std::nullopt;
    }
    if (separator != 0) {
      At(out, length++) = kPathSeparator;
    }
    std::ranges::copy(name, out.begin() + static_cast<std::ptrdiff_t>(length));
    length += name.size();
  }
  At(out, length) = '\0';
  return length;
}

void CardBrowser::OpenBeside(std::size_t column) {
  const std::size_t beside = column + 1;
  std::array<char, kCardPathBytes> path{};
  CardFolder &folder = At(std::span{m_Folders}, beside);
  const std::optional<std::size_t> length = FolderPath(beside, path);
  if (length) {
    Read(std::string_view{path.data(), *length}, folder);
  } else {
    folder.Clear();
  }
  At(std::span{m_Rows}, beside).Clear();
  m_nColumns = beside + 1;
}

void CardBrowser::Follow() {
  m_nFirst = m_nColumns >= kInView ? m_nColumns - kInView : 0;
  for (std::size_t column = 0; column < m_nColumns; ++column) {
    At(std::span{m_Rows}, column).Reveal(ListOf(column));
  }
}

RowList CardBrowser::ListOf(std::size_t column) const {
  return {.rows = Folder(column).Names().size(), .in_view = m_nRowsInView};
}

}  // namespace prvsly::next
