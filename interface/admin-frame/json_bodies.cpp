/**
 * @file json_bodies.cpp
 * @brief JSON answers kept in lent bodies: see `json_bodies.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/json_bodies.hpp"

namespace prvsly::admin {

std::size_t JsonBody::Read(std::size_t offset, std::span<char> out) const {
  if (offset >= m_Text.size()) {
    return 0;
  }
  return m_Text.copy(out.data(), out.size(), offset);
}

}  // namespace prvsly::admin
