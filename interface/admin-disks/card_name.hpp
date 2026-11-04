/**
 * @file card_name.hpp
 * @brief The names of files on the card that a request may send: a disc's, a copy's, a system's.
 *
 * A name a request sends is checked against this rule before it is looked up
 * in a listing of the card, and it is only ever compared with the names the
 * card lists, never joined into a path. The rule leaves out every separator,
 * every space and every character outside ASCII. Pure, so
 * `known_systems_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_DISKS_CARD_NAME_HPP_
#define PRVSLY_INTERFACE_ADMIN_DISKS_CARD_NAME_HPP_

#include <cstddef>
#include <string_view>

namespace prvsly::admin {

/// The most bytes of a name a request may send: `64`. A longer name is no name of the card's.
inline constexpr std::size_t kCardNameBytesMax = 64;

/**
 * @brief Whether a text is a name a request may send: `^[A-Za-z0-9._-]{1,64}$`.
 * @param text Any text.
 * @return `true` for `1` to `kCardNameBytesMax` letters of ASCII, digits, `.`, `_` and `-`; `false` for anything else, the empty text included.
 */
[[nodiscard]] bool IsCardName(std::string_view text);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_DISKS_CARD_NAME_HPP_
