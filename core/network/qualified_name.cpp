/**
 * @file qualified_name.cpp
 * @brief The hostname under a domain: see `qualified_name.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/network/qualified_name.hpp"

#include "core/text/span_writer.hpp"

namespace prvsly {

namespace {

constexpr char kDomainSeparator = '.';  ///< Between a hostname and its domain.

}  // namespace

std::string_view QualifiedName(std::string_view name, std::string_view domain, std::span<char> out) {  // NOLINT(bugprone-easily-swappable-parameters): the hostname and its domain are two texts of one kind
  if (domain.empty()) {
    return name;
  }
  SpanWriter writer(out);
  writer.Append(name);
  writer.Append(std::string_view(&kDomainSeparator, 1));
  writer.Append(domain);
  return writer.Failed() ? name : writer.Written();
}

}  // namespace prvsly
