/**
 * @file panel_order.cpp
 * @brief Which of the Control Board's panels are open: see `panel_order.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/panel_order.hpp"

#include "core/memory/span_at.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>

namespace prvsly::f12 {

std::optional<PanelId> PanelOrder::Key() const {
  if (m_nCount == 0) {
    return std::nullopt;
  }
  return m_Panels.front();
}

bool PanelOrder::IsOpen(PanelId panel) const { return std::ranges::find(FrontToBack(), panel) != FrontToBack().end(); }

bool PanelOrder::Raise(PanelId panel) {
  if (Key() == panel) {
    return false;
  }
  const std::span<PanelId> open = std::span{m_Panels}.first(m_nCount);
  const auto found = std::ranges::find(open, panel);
  if (found != open.end()) {
    // The panels in front of it move back one place, the ones behind stay.
    std::ranges::rotate(open.begin(), found, found + 1);
    return true;
  }
  // A panel not open leaves room for it, as the order holds each panel once.
  const std::span<PanelId> grown = std::span{m_Panels}.first(++m_nCount);
  std::ranges::rotate(grown, grown.end() - 1);
  grown.front() = panel;
  return true;
}

bool PanelOrder::Close(PanelId panel) {
  const std::span<PanelId> open = std::span{m_Panels}.first(m_nCount);
  const auto found = std::ranges::find(open, panel);
  if (found == open.end()) {
    return false;
  }
  std::ranges::rotate(found, found + 1, open.end());
  --m_nCount;
  return true;
}

int EntryOf(PanelId panel) {
  const std::span<const Entry> entries = Entries();
  const auto found = std::ranges::find_if(entries, [panel](const Entry &entry) { return entry.opens == panel; });
  return static_cast<int>(found - entries.begin());
}

}  // namespace prvsly::f12
