/**
 * @file ip_text.hpp
 * @brief Whether a text is an IP address written out.
 *
 * A `Host` header names the machine asked, and an address written out is safe
 * to take for it: a browser sends one only where it was given one to connect
 * to. Both forms are read strictly, the whole text or none, with no zone, no
 * port, no brackets and no blank. Pure, so `core/network/ip_text_test.cpp`
 * tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NETWORK_IP_TEXT_HPP_
#define PRVSLY_CORE_NETWORK_IP_TEXT_HPP_

#include "core/text/span_writer.hpp"

#include <cstdint>
#include <string_view>

namespace prvsly {

/**
 * @brief Writes an IPv4 address in dotted decimal.
 * @param out Where the text goes; it fails if the text does not fit.
 * @param address The address with its first number in the top byte, so `192.168.1.20` is `0xC0A80114`.
 */
void AppendIpv4(SpanWriter &out, std::uint32_t address);

/**
 * @brief Whether a text is an IPv4 address in dotted decimal.
 * @param text Any text.
 * @return `true` for four numbers from `0` to `255` in decimal, one to three
 *         digits each and none with a leading `0` unless it is `0`, joined by
 *         `.`, such as `192.168.1.20`; `false` for anything else.
 */
[[nodiscard]] bool IsIpv4Text(std::string_view text);

/**
 * @brief Whether a text is an IPv6 address.
 * @param text Any text, without the brackets a URL puts around it.
 * @return `true` for eight groups of one to four hexadecimal digits in either
 *         case joined by `:`, with at most one `::` standing for one group or
 *         more, and with an IPv4 address in place of the last two groups,
 *         such as `::1`, `fe80::2` and `::ffff:192.168.1.20`; `false` for
 *         anything else, a zone such as `%en0` included.
 */
[[nodiscard]] bool IsIpv6Text(std::string_view text);

}  // namespace prvsly

#endif  // PRVSLY_CORE_NETWORK_IP_TEXT_HPP_
