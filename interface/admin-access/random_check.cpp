/**
 * @file random_check.cpp
 * @brief The check of the source of randomness: see `random_check.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-access/random_check.hpp"

#include <algorithm>

namespace prvsly::admin {

namespace {

/**
 * @brief Whether any byte is not zero.
 * @param bytes Any bytes.
 * @return `true` if one of them is not `0`.
 */
bool HasSomething(std::span<const std::uint8_t> bytes) {
  return std::ranges::any_of(bytes, [](std::uint8_t byte) { return byte != 0; });
}

}  // namespace

bool DrawLooksSound(std::span<const std::uint8_t> first, std::span<const std::uint8_t> second) {
  return !first.empty() && first.size() == second.size() && HasSomething(first) && HasSomething(second) && !std::ranges::equal(first, second);
}

}  // namespace prvsly::admin
