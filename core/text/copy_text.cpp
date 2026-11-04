/**
 * @file copy_text.cpp
 * @brief Text into a C string's buffer: see `copy_text.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/text/copy_text.hpp"

#include "core/memory/span_at.hpp"

#include <algorithm>

namespace prvsly {

void CopyText(std::string_view text, std::span<char> out) {
  if (out.empty()) {
    return;
  }
  const std::size_t length = std::min(text.size(), out.size() - 1);
  std::copy_n(text.begin(), length, out.begin());
  At(out, length) = '\0';
}

}  // namespace prvsly
