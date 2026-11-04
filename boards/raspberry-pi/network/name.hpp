/**
 * @file name.hpp
 * @brief The name the Pi is known by on the network.
 *
 * Its user chooses it with `hostname` in `cmdline.txt` or the settings file
 * (`core/settings/settings.h`). The Pi asks DHCP for its address under that
 * name, so a router that answers name.local from its DHCP table finds it
 * there. Once the network is up, the Pi's own mDNS responder
 * (`responder.hpp`) answers for name.local as well, so the name leads to
 * the Pi under whatever address DHCP gave it, also where no router
 * answers.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_NETWORK_NAME_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_NETWORK_NAME_HPP_

class CNetSubSystem;

namespace prvsly {

/**
 * @brief Chooses the hostname from the setting, for the network to be
 *        created with and for `NetworkName()`; `StartNetwork()` calls it as
 *        the Pi starts, whether or not a network is chosen.
 *
 * A setting that is no hostname (`prvsly_hostname_valid()`) is logged as a
 * warning, `"hostname="`, the setting, `" is no hostname; the Pi is called "`
 * and the default, which takes its place.
 *
 * @param setting `hostname`'s value, any text: `2` to `30` letters, digits
 *        and inner hyphens make a hostname; `nullptr` without the setting.
 * @return The name: the setting if it is a hostname, else
 *         `PRVSLY_SETTING_HOSTNAME_DEFAULT`, `"previously"`. Valid as long
 *         as the setting is.
 */
const char *ChooseHostname(const char *setting);

/**
 * @brief Answers mDNS queries for the network's hostname from when DHCP
 *        has given it an address.
 *
 * Call once, for the one network; `StartNetwork()` does, once the stack is
 * up. The responder waits for the address, probes for the name and logs
 * the one it settles on.
 *
 * @param network The network, created with `ChooseHostname()`'s name; it
 *        lives as long as the Pi runs.
 */
void StartNameService(CNetSubSystem *network);

/**
 * @brief The name the Pi answers to on the network, without `".local"`.
 *
 * The responder adds `"-2"`, `"-3"` and on, up to `"-99"`, while another
 * host has the name, so once it has settled, that name; before, and with
 * the network off, the hostname `ChooseHostname()` chose, or
 * `"previously"` before that. The emulator's `gethostname()` gives it
 * (`prvsly_network_name()`).
 *
 * @return The name, valid until the next call of a function here.
 */
const char *NetworkName();

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_NETWORK_NAME_HPP_
