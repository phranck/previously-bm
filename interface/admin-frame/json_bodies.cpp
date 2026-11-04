/**
 * @file json_bodies.cpp
 * @brief JSON bodies kept for answers too large for their own buffer: see `json_bodies.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/json_bodies.hpp"

#include <algorithm>

namespace prvsly::admin {

json::Writer &JsonBody::Begin() {
  m_bTaken = true;
  m_nSize = 0;
  return m_Writer.emplace(m_Bytes);
}

bool JsonBody::Finish() {
  if (!m_Writer || m_Writer->Failed()) {
    m_nSize = 0;
    return false;
  }
  m_nSize = m_Writer->Written().size();
  return true;
}

std::size_t JsonBody::Read(std::size_t offset, std::span<char> out) const {
  if (offset >= m_nSize) {
    return 0;
  }
  const std::size_t count = std::min(out.size(), m_nSize - offset);
  std::ranges::copy(std::span{m_Bytes}.subspan(offset, count), out.begin());
  return count;
}

JsonBody *JsonBodies::Take() {
  for (JsonBody &body : m_Bodies) {
    if (body.Free()) {
      return &body;
    }
  }
  return nullptr;
}

}  // namespace prvsly::admin
