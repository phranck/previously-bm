/**
 * @file name.cpp
 * @brief The name the Pi is known by on the network: see `name.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/network/name.hpp"

#include "boards/raspberry-pi/network/log_source.hpp"

#include "boards/raspberry-pi/log/log.hpp"
#include "boards/raspberry-pi/network/responder.hpp"
#include "core/settings/settings.h"

namespace prvsly {

namespace {

// There is one network, so its hostname is the program's. ChooseHostname()
// sets it as the network starts, before any task runs; afterwards Circle's
// tasks read it on core 0, and the emulator gets a snapshot through that owner.

/// The hostname `ChooseHostname()` chose; `"previously"`
/// (`PRVSLY_SETTING_HOSTNAME_DEFAULT`) until then. The responder starts
/// with it, and `NetworkName()` gives it until the responder settles.
const char *s_pHostname = PRVSLY_SETTING_HOSTNAME_DEFAULT;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one network's, see above

}  // namespace

const char *ChooseHostname(const char *setting) {
  s_pHostname = prvsly_hostname(setting);
  if (setting != nullptr && s_pHostname != setting) {
    LogLine(kNetworkLogSource, LogWarning) << "hostname=" << setting << " is no hostname; the Pi is called "
                                    << s_pHostname;
  }
  return s_pHostname;
}

void StartNameService(CNetSubSystem *network) { StartResponder(network, s_pHostname); }

const char *NetworkName() {
  const char *answered = ResponderName();
  return answered != nullptr ? answered : s_pHostname;
}

}  // namespace prvsly
