/**
 * @file query_number.cpp
 * @brief How a value of a request's query is read as a number: see `query_number.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-http/query_number.hpp"

#include "core/numbers/whole_number.hpp"
#include "interface/admin-http/query.hpp"

namespace prvsly::http {

std::optional<long> QueryNumber(std::string_view query, std::string_view key, NumberRange range) {  // NOLINT(bugprone-easily-swappable-parameters): the query, then the key looked for in it, as a reader names them
  const std::optional<std::string_view> value = http::QueryValue(query, key);
  if (!value || value->size() > kQueryNumberChars) {
    return std::nullopt;
  }
  const std::optional<long> number = DecimalOrHexNumber<long>(*value);
  if (!number || *number < range.minimum || *number > range.maximum) {
    return std::nullopt;
  }
  return number;
}

}  // namespace prvsly::http
