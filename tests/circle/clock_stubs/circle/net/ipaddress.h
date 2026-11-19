//
// ipaddress.h
//
// Address stand-in for Circle's NTP client test.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_PATCHES_CLOCK_STUBS_NET_IPADDRESS_H_
#define PRVSLY_PATCHES_CLOCK_STUBS_NET_IPADDRESS_H_

#include <circle/types.h>

#include <array>
#include <cstring>

/// The bytes of an IPv4 address: `4`, as Circle's `IP_ADDRESS_SIZE`.
#define IP_ADDRESS_SIZE 4

/// @brief Circle's IPv4 address, as `CNTPClient` uses it: it keeps four bytes and gives them back.
class CIPAddress {
 public:
  /// @brief Makes the address `0.0.0.0`.
  CIPAddress() = default;

  /// @brief Makes the address from its four bytes.
  /// @param address The bytes, most significant first.
  explicit CIPAddress(const u8 *address) { std::memcpy(m_Address.data(), address, IP_ADDRESS_SIZE); }

  /// @brief The address's bytes.
  /// @return Its four bytes, most significant first, valid as long as the address.
  [[nodiscard]] const u8 *Get() const { return m_Address.data(); }

 private:
  std::array<u8, IP_ADDRESS_SIZE> m_Address{};  ///< The bytes, most significant first; all `0` by default.
};

#endif  // PRVSLY_PATCHES_CLOCK_STUBS_NET_IPADDRESS_H_
