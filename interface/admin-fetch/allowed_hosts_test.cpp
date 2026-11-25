/**
 * @file allowed_hosts_test.cpp
 * @brief Tests which hosts a fetch may reach and which IPv4 addresses are public (`allowed_hosts.hpp`).
 *
 * The hosts are those the Python admin's `test_fetching.py` allows and
 * refuses for GitHub's release downloads.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-fetch/allowed_hosts.hpp"

#include <array>
#include <string_view>

namespace {

using prvsly::fetch::AllowedHost;
using prvsly::fetch::HostAllowed;
using prvsly::fetch::Ipv4Address;
using prvsly::fetch::IsPublicAddress;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "allowed hosts";

/// The hosts `test_fetching.py` allows: two by name and GitHub's asset host with those below it.
constexpr std::array kGitHubHosts{
    AllowedHost{.name = "api.github.com"},
    AllowedHost{.name = "github.com"},
    AllowedHost{.name = "githubusercontent.com", .below = true},
};

/** @brief Checks the hosts `test_fetching.py` allows and refuses. */
void TestHostsAreAllowedByName() {
  for (const std::string_view host : {"github.com", "api.github.com", "githubusercontent.com", "release-assets.githubusercontent.com"}) {
    Check(HostAllowed(host, kGitHubHosts), kName, "a host of the list, or below one that allows it, is allowed");
  }
  for (const std::string_view host : {"github.com.example.com", "example.com", "uploads.github.com", "xgithubusercontent.com", "githubusercontent.com.", ""}) {
    Check(!HostAllowed(host, kGitHubHosts), kName, "any other host is refused, one below a host allowed by name alone too");
  }
  Check(!HostAllowed("github.com", {}), kName, "no hosts allow nothing");
  constexpr std::array kEmptyName{AllowedHost{.name = "", .below = true}};
  Check(!HostAllowed("github.com", kEmptyName), kName, "an empty name allows nothing");
}

/** @brief Checks that the ranges set aside are refused and the rest of the internet is not. */
void TestOnlyPublicAddressesAreReached() {
  for (const Ipv4Address &address : {
           Ipv4Address{0, 0, 0, 0},
           Ipv4Address{10, 1, 2, 3},
           Ipv4Address{100, 64, 0, 1},
           Ipv4Address{100, 127, 255, 255},
           Ipv4Address{127, 0, 0, 1},
           Ipv4Address{169, 254, 1, 1},
           Ipv4Address{172, 16, 0, 1},
           Ipv4Address{172, 31, 255, 255},
           Ipv4Address{192, 0, 0, 8},
           Ipv4Address{192, 0, 2, 1},
           Ipv4Address{192, 168, 1, 10},
           Ipv4Address{198, 18, 0, 1},
           Ipv4Address{198, 19, 255, 255},
           Ipv4Address{198, 51, 100, 1},
           Ipv4Address{203, 0, 113, 1},
           Ipv4Address{224, 0, 0, 1},
           Ipv4Address{239, 255, 255, 255},
           Ipv4Address{240, 0, 0, 1},
           Ipv4Address{255, 255, 255, 255},
       }) {
    Check(!IsPublicAddress(address), kName, "an address in a range set aside is not public");
  }
  for (const Ipv4Address &address : {
           Ipv4Address{1, 1, 1, 1},
           Ipv4Address{9, 255, 255, 255},
           Ipv4Address{11, 0, 0, 0},
           Ipv4Address{100, 63, 255, 255},
           Ipv4Address{100, 128, 0, 0},
           Ipv4Address{172, 15, 255, 255},
           Ipv4Address{172, 32, 0, 0},
           Ipv4Address{198, 17, 255, 255},
           Ipv4Address{198, 20, 0, 0},
           Ipv4Address{207, 241, 224, 2},
           Ipv4Address{223, 255, 255, 255},
       }) {
    Check(IsPublicAddress(address), kName, "an address beside the ranges set aside is public");
  }
}

}  // namespace

int main() {
  TestHostsAreAllowedByName();
  TestOnlyPublicAddressesAreReached();
  return prvsly::test::Finish();
}
