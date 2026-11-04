/**
 * @file same_bytes.cpp
 * @brief Two secrets compared without telling where they differ: see `same_bytes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-crypto/same_bytes.hpp"

#include "core/memory/span_at.hpp"

#include <cstddef>

namespace prvsly::crypto {

bool SameBytes(std::span<const std::uint8_t> one, std::span<const std::uint8_t> other) {
  if (one.size() != other.size()) {
    return false;
  }
  unsigned difference = 0;
  for (std::size_t index = 0; index < one.size(); ++index) {
    difference |= static_cast<unsigned>(At(one, index)) ^ static_cast<unsigned>(At(other, index));
  }
  return difference == 0;
}

}  // namespace prvsly::crypto
