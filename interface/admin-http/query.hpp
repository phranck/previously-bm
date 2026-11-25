/**
 * @file query.hpp
 * @brief How a request's query is read: the value of a key as it is written, and a value as a browser encoded it, decoded into a text or into a buffer; and a web address's path escaped and unescaped.
 *
 * The test endpoints and the admin's routes read their parameters here, so a
 * key is found the same way everywhere. Pure, so `query_test.cpp` tests it on
 * the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_HTTP_QUERY_HPP_
#define PRVSLY_INTERFACE_ADMIN_HTTP_QUERY_HPP_

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace prvsly::http {

/**
 * @brief The value of a key in a query, as it is written.
 * @param query The text after a request's `?`, its parameters apart by `&`; empty for none.
 * @param key The key, not empty: `"id"`, `"usage"`.
 * @return The text after the `=` of the first parameter named @p key, empty for `key` alone or `key=`, and not decoded; `std::nullopt` if no parameter is named @p key, also where @p key only stands in a value or in another key.
 */
[[nodiscard]] std::optional<std::string_view> QueryValue(std::string_view query, std::string_view key);

/**
 * @brief A value as a browser encodes it in a query, decoded as Python's `urllib.parse.unquote_plus()` decodes it.
 *
 * A browser writes a comma as `%2C` and a space as `+`. A `%` followed by two
 * hex digits, in either case, is the byte they name; a `%` followed by
 * anything else stays as it is. Python turns bytes that are no UTF-8 into
 * U+FFFD; here they stay as they are, which no value a route compares with
 * a name or reads as a number tells apart.
 *
 * @param text The value, as `QueryValue()` gives it.
 * @return The decoded bytes, which need not be UTF-8.
 */
[[nodiscard]] std::string FormDecoded(std::string_view text);

/**
 * @brief A part of a web address decoded as Python's `urllib.parse.unquote()` decodes it.
 *
 * As `FormDecoded()`, except that a `+` stays a `+`, since only a form writes
 * a space that way. Bytes that are no UTF-8 stay as they are, where Python
 * turns them into U+FFFD.
 *
 * @param text A path or one of its steps, as written in the address.
 * @return The decoded bytes, which need not be UTF-8.
 */
[[nodiscard]] std::string PercentDecoded(std::string_view text);

/**
 * @brief A text written into a web address's path as Python's `urllib.parse.quote()` writes it with its default `safe="/"`.
 * @param text Any bytes, UTF-8 for a name.
 * @return @p text with every byte but the ASCII letters and digits and `_`, `.`, `-`, `~` and `/` written as `%XX`, in upper case hex.
 */
[[nodiscard]] std::string PercentEncoded(std::string_view text);

/**
 * @brief The value of a key in a query as the text it stands for, decoded as `FormDecoded()` decodes it, into a buffer.
 * @param query The query, as for `QueryValue()`.
 * @param key The key.
 * @param out Where the text goes, without a terminating NUL.
 * @return The bytes written, `0` for an empty value; `std::nullopt` if the key is missing or the text does not fit @p out.
 */
[[nodiscard]] std::optional<std::size_t> QueryText(std::string_view query, std::string_view key, std::span<char> out);

}  // namespace prvsly::http

#endif  // PRVSLY_INTERFACE_ADMIN_HTTP_QUERY_HPP_
