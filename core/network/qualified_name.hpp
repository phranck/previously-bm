/**
 * @file qualified_name.hpp
 * @brief The name a network knows a machine by: its hostname under the domain the router's DHCP gave it.
 *
 * A router answers for a machine under its own domain, such as `next5.fritz.box`,
 * and a person types that name into a browser. The admin takes a `Host` that names
 * this machine (`interface/admin-frame/origin.hpp`), so the machine has to say the
 * name it is known by, domain included. Pure, so `qualified_name_test.cpp` tests it
 * on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NETWORK_QUALIFIED_NAME_HPP_
#define PRVSLY_CORE_NETWORK_QUALIFIED_NAME_HPP_

#include <span>
#include <string_view>

namespace prvsly {

/**
 * @brief The hostname under a domain.
 * @param name The hostname without a domain, such as `next5`.
 * @param domain The domain the network gave, such as `fritz.box`; empty if it gave none.
 * @param out Where the joined name goes, when there is one; not NUL-terminated.
 * @return `name`, `.` and @p domain written into @p out, such as `next5.fritz.box`, as a view of @p out; the
 *         view of @p name itself where @p domain is empty or the joined name does not fit @p out.
 */
[[nodiscard]] std::string_view QualifiedName(std::string_view name, std::string_view domain, std::span<char> out);

}  // namespace prvsly

#endif  // PRVSLY_CORE_NETWORK_QUALIFIED_NAME_HPP_
