/**
 * @file span_at.hpp
 * @brief Bounds-checked indexing of a `std::span`.
 *
 * C++20's `std::span` has no `at()`; its `operator[]` doesn't check the
 * index. `At()` checks it, as the C++ Core Guidelines' `gsl::at()` does, and
 * stops the program on a bad index, the way `std::array::at()` does in a
 * kernel built without exceptions (SEI CERT CTR50-CPP).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_MEMORY_SPAN_AT_HPP_
#define PRVSLY_CORE_MEMORY_SPAN_AT_HPP_

#include <cstddef>
#include <span>

namespace prvsly {

/**
 * @brief An element of a span, checked.
 * @param items Any span.
 * @param index The element's index, from `0` to `items.size() - 1`. Any
 *        other index stops the program with `__builtin_trap()`.
 * @return The element.
 */
template <typename T, std::size_t Extent>
constexpr T &At(std::span<T, Extent> items, std::size_t index) {
  if (index >= items.size()) {
    __builtin_trap();
  }
  return items[index];  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): checked above
}

}  // namespace prvsly

#endif  // PRVSLY_CORE_MEMORY_SPAN_AT_HPP_
