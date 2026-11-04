/**
 * @file config_lines.hpp
 * @brief The lines of a `config.txt`, one after another, for `kernel_place.cpp`, which reads the file.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_KERNEL_CONFIG_LINES_HPP_
#define PRVSLY_INTERFACE_ADMIN_KERNEL_CONFIG_LINES_HPP_

#include <cstddef>
#include <string_view>

namespace prvsly::admin {

/// What ends a line of `config.txt`: `'\n'`.
inline constexpr char kConfigLineEnd = '\n';

/// What stands before the line end of a file written on Windows: `'\r'`, which a line is read without.
inline constexpr char kConfigCarriageReturn = '\r';

/** @brief One line of a text, and where it starts. */
struct ConfigLine {
  std::size_t start = 0;    ///< Its first byte's place in the text; `0` by default.
  std::string_view text{};  ///< The line without its line end and a `'\r'` before it; empty by default.
};

/**
 * @brief Calls a visitor with each line of a text, in order, until it says stop.
 * @tparam Visit A call `bool(ConfigLine)` that answers `true` to stop.
 * @param text The text; a last line without a line end counts.
 * @param visit The call.
 */
template <typename Visit>
void EachConfigLine(std::string_view text, Visit visit) {
  std::size_t start = 0;
  while (start < text.size()) {
    const std::size_t end = text.find(kConfigLineEnd, start);
    std::string_view line = text.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start);
    if (line.ends_with(kConfigCarriageReturn)) {
      line.remove_suffix(1);
    }
    if (visit(ConfigLine{.start = start, .text = line}) || end == std::string_view::npos) {
      return;
    }
    start = end + 1;
  }
}

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_KERNEL_CONFIG_LINES_HPP_
