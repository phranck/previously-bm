/**
 * @file next_rows.cpp
 * @brief The chosen row of a list and how far it is scrolled: see
 *        `next_rows.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_rows.hpp"

#include <algorithm>

namespace prvsly::next {

namespace {

/**
 * @brief The rows a list shows at once.
 * @param list The list.
 * @return `RowList::in_view`, or `1` for `0`.
 */
std::size_t RowsShown(const RowList &list) { return std::max<std::size_t>(list.in_view, 1); }

}  // namespace

std::optional<std::size_t> RowChoice::Toward(Move move, std::size_t rows) const {
  if (rows == 0 || (move != Move::Up && move != Move::Down)) {
    return std::nullopt;
  }
  std::size_t target = 0;
  if (move == Move::Up) {
    target = m_Chosen ? (*m_Chosen > 0 ? *m_Chosen - 1 : 0) : rows - 1;
  } else {
    target = m_Chosen ? std::min(*m_Chosen + 1, rows - 1) : 0;
  }
  return target == m_Chosen ? std::nullopt : std::optional<std::size_t>{target};
}

bool RowChoice::Pick(std::size_t row, const RowList &list) {
  if (row >= list.rows) {
    return false;
  }
  m_Chosen = row;
  Reveal(list);
  return true;
}

bool RowChoice::Step(Move move, const RowList &list) {
  const std::optional<std::size_t> target = Toward(move, list.rows);
  return target && Pick(*target, list);
}

bool RowChoice::Scroll(Move move, const RowList &list) {
  if (move != Move::Up && move != Move::Down) {
    return false;
  }
  const std::size_t kept = move == Move::Up ? (m_nTop > 0 ? m_nTop - 1 : 0) : std::min(m_nTop + 1, MostTop(list));
  const bool moved = kept != m_nTop;
  m_nTop = kept;
  return moved;
}

void RowChoice::Reveal(const RowList &list) {
  const std::size_t in_view = RowsShown(list);
  if (m_Chosen) {
    if (*m_Chosen < m_nTop) {
      m_nTop = *m_Chosen;
    } else if (*m_Chosen >= m_nTop + in_view) {
      m_nTop = *m_Chosen + 1 - in_view;
    }
  }
  m_nTop = std::min(m_nTop, MostTop(list));
}

std::size_t RowChoice::MostTop(const RowList &list) {
  const std::size_t in_view = RowsShown(list);
  return list.rows > in_view ? list.rows - in_view : 0;
}

}  // namespace prvsly::next
