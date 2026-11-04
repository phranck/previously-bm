/**
 * @file cookie.hpp
 * @brief Finds one cookie in a request's `Cookie` header.
 *
 * Reads the header leniently, because a browser sends what it stored: pairs
 * separated by `;`, blanks around names and values, and sometimes a pair that
 * is none. A pair that cannot be read is skipped and never hides one after
 * it. If a name is there twice, the last one counts, since a browser sends
 * the cookie with the longest path first and the server reads the one set
 * last. Pure, so `cookie_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_HTTP_COOKIE_HPP_
#define PRVSLY_INTERFACE_ADMIN_HTTP_COOKIE_HPP_

#include <optional>
#include <string_view>

namespace prvsly::http {

/**
 * @brief The value of a cookie.
 * @param header The value of a `Cookie` header, also empty.
 * @param name The cookie's whole name, case-sensitive.
 * @return The value without the blanks around it, a view into @p header; the
 *         last one if the name is there more than once; `std::nullopt` if the
 *         header has no pair with this name.
 */
[[nodiscard]] std::optional<std::string_view> CookieValue(std::string_view header, std::string_view name);

}  // namespace prvsly::http

#endif  // PRVSLY_INTERFACE_ADMIN_HTTP_COOKIE_HPP_
