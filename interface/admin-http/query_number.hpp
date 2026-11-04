/**
 * @file query_number.hpp
 * @brief How a value of a request's query is read as a whole number in a range.
 *
 * The test endpoints (`interface/test-api/testapi.cpp`) and the admin's routes
 * read their parameters here, so a value too long to read is refused the same
 * way everywhere rather than taken as none. Knows nothing of Circle, so
 * `query_number_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_HTTP_QUERY_NUMBER_HPP_
#define PRVSLY_INTERFACE_ADMIN_HTTP_QUERY_NUMBER_HPP_

#include <cstddef>
#include <optional>
#include <string_view>

namespace prvsly::http {

/// The most characters a query value may have to be read as a number: `15`. A longer one is refused, as is an empty one.
inline constexpr std::size_t kQueryNumberChars = 15;

/** @brief The values a query number may take; each use names both ends. */
struct NumberRange {
  long minimum = 0;  ///< The smallest value, any `long`; `0` by default.
  long maximum = 0;  ///< The largest value, from `minimum` up; `0` by default.
};

/**
 * @brief The value of a key in a query as a whole number.
 * @param query The query, as for `http::QueryValue()` (`query.hpp`).
 * @param key The key.
 * @param range The values it may take.
 * @return The number, written decimal, negative with a `-`, or hexadecimal after `0x` (`DecimalOrHexNumber()` in `core/numbers/whole_number.hpp`); `std::nullopt` if the key is missing, its value is empty, longer than `kQueryNumberChars`, not such a number all through, or outside @p range.
 */
std::optional<long> QueryNumber(std::string_view query, std::string_view key, NumberRange range);

}  // namespace prvsly::http

#endif  // PRVSLY_INTERFACE_ADMIN_HTTP_QUERY_NUMBER_HPP_
