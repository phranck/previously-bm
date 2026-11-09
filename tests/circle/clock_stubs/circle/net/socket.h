//
// socket.h
//
// UDP socket stand-in that returns one NTP packet of the test's choosing.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_PATCHES_CLOCK_STUBS_NET_SOCKET_H_
#define PRVSLY_PATCHES_CLOCK_STUBS_NET_SOCKET_H_

#include <circle/net/in.h>
#include <circle/net/ipaddress.h>
#include <circle/net/netsubsystem.h>
#include <circle/types.h>

#include <cstring>

namespace circle_clock_test {
extern unsigned ntp_seconds;
}

class CSocket {
 public:
  CSocket([[maybe_unused]] CNetSubSystem *network, [[maybe_unused]] int protocol) {}
  ~CSocket() = default;

  int Connect([[maybe_unused]] const CIPAddress &address, [[maybe_unused]] u16 port) { return 0; }

  int Send([[maybe_unused]] const void *buffer, unsigned length, [[maybe_unused]] int flags) { return static_cast<int>(length); }

  int Receive(void *buffer, unsigned length, [[maybe_unused]] int flags) {
    if (length < 48) {
      return 0;
    }
    std::memset(buffer, 0, 48);
    auto *bytes = static_cast<u8 *>(buffer);
    bytes[40] = static_cast<u8>(circle_clock_test::ntp_seconds >> 24U);
    bytes[41] = static_cast<u8>(circle_clock_test::ntp_seconds >> 16U);
    bytes[42] = static_cast<u8>(circle_clock_test::ntp_seconds >> 8U);
    bytes[43] = static_cast<u8>(circle_clock_test::ntp_seconds);
    return 48;
  }
};

#endif  // PRVSLY_PATCHES_CLOCK_STUBS_NET_SOCKET_H_
