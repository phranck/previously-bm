/**
 * @file cookie.cpp
 * @brief The cookie lookup: see `cookie.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-http/cookie.hpp"

#include "core/text/trim.hpp"

namespace prvsly::http {

namespace {

constexpr char kPairSeparator = ';';        ///< Between the pairs of a `Cookie` header.
constexpr char kNameValueSeparator = '=';   ///< Between a pair's name and value.
constexpr std::string_view kBlanks = " \t"; ///< What is left out around a name and a value.

}  // namespace

std::optional<std::string_view> CookieValue(std::string_view header, std::string_view name) {  // NOLINT(bugprone-easily-swappable-parameters): the header and the name looked for
  std::optional<std::string_view> found;
  while (!header.empty()) {
    const std::size_t end = header.find(kPairSeparator);
    const std::string_view pair = header.substr(0, end);
    header.remove_prefix(end == std::string_view::npos ? header.size() : end + 1);
    const std::size_t equals = pair.find(kNameValueSeparator);
    if (equals != std::string_view::npos && TrimmedText(pair.substr(0, equals), kBlanks) == name) {
      found = TrimmedText(pair.substr(equals + 1), kBlanks);
    }
  }
  return found;
}

}  // namespace prvsly::http
