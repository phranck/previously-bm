/**
 * @file allowed_hosts.cpp
 * @brief Which hosts a fetch may reach, and which IPv4 addresses are public: see `allowed_hosts.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-fetch/allowed_hosts.hpp"

#include <algorithm>

namespace prvsly::fetch {

namespace {

/// Between the parts of a host: `'.'`.
constexpr char kHostDot = '.';

/// Bits in a byte: `8`.
constexpr unsigned kByteBits = 8;

/// Bits in an IPv4 address: `32`.
constexpr unsigned kAddressBits = 32;

/** @brief A range of IPv4 addresses that is not on the public internet. */
struct SetAside {
  std::uint32_t first = 0;  ///< The range's first address, most significant byte first; `0` by default.
  unsigned bits = 0;        ///< How many leading bits every address of the range shares with `first`, from `1` to `32`; `0` by default, which no range in `kSetAside` has.
};

/**
 * @brief An address as one number.
 * @param first The most significant byte.
 * @param second The second.
 * @param third The third.
 * @param fourth The least significant byte.
 * @return The four bytes, most significant first.
 */
constexpr std::uint32_t Address(std::uint8_t first, std::uint8_t second, std::uint8_t third, std::uint8_t fourth) {
  return (static_cast<std::uint32_t>(first) << (3 * kByteBits)) | (static_cast<std::uint32_t>(second) << (2 * kByteBits)) |
         (static_cast<std::uint32_t>(third) << kByteBits) | fourth;
}

/// The ranges RFC 6890 sets aside, as `IsPublicAddress()` names them.
constexpr std::array kSetAside{
    SetAside{.first = Address(0, 0, 0, 0), .bits = 8},         // This network.
    SetAside{.first = Address(10, 0, 0, 0), .bits = 8},        // Private.
    SetAside{.first = Address(100, 64, 0, 0), .bits = 10},     // Shared, behind a carrier's NAT.
    SetAside{.first = Address(127, 0, 0, 0), .bits = 8},       // Loopback.
    SetAside{.first = Address(169, 254, 0, 0), .bits = 16},    // Link-local.
    SetAside{.first = Address(172, 16, 0, 0), .bits = 12},     // Private.
    SetAside{.first = Address(192, 0, 0, 0), .bits = 24},      // Protocol assignments.
    SetAside{.first = Address(192, 0, 2, 0), .bits = 24},      // Documentation.
    SetAside{.first = Address(192, 168, 0, 0), .bits = 16},    // Private.
    SetAside{.first = Address(198, 18, 0, 0), .bits = 15},     // Benchmarks.
    SetAside{.first = Address(198, 51, 100, 0), .bits = 24},   // Documentation.
    SetAside{.first = Address(203, 0, 113, 0), .bits = 24},    // Documentation.
    SetAside{.first = Address(224, 0, 0, 0), .bits = 4},       // Multicast.
    SetAside{.first = Address(240, 0, 0, 0), .bits = 4},       // Reserved, with the broadcast.
};

/**
 * @brief Whether an address lies in a range.
 * @param address The address, most significant byte first.
 * @param range The range.
 * @return `true` where the address shares the range's leading bits.
 */
constexpr bool InRange(std::uint32_t address, const SetAside &range) {
  const std::uint32_t mask = ~std::uint32_t{0} << (kAddressBits - range.bits);
  return (address & mask) == range.first;
}

}  // namespace

bool HostAllowed(std::string_view host, std::span<const AllowedHost> hosts) {
  if (host.empty()) {
    return false;
  }
  return std::ranges::any_of(hosts, [host](const AllowedHost &allowed) {
    if (allowed.name.empty()) {
      return false;
    }
    if (host == allowed.name) {
      return true;
    }
    return allowed.below && host.size() > allowed.name.size() && host.ends_with(allowed.name) &&
           host.at(host.size() - allowed.name.size() - 1) == kHostDot;
  });
}

bool IsPublicAddress(const Ipv4Address &address) {
  const std::uint32_t number = Address(address.at(0), address.at(1), address.at(2), address.at(3));
  return std::ranges::none_of(kSetAside, [number](const SetAside &range) { return InRange(number, range); });
}

}  // namespace prvsly::fetch
