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

#include <array>
#include <cstddef>
#include <cstring>

namespace circle_clock_test {
/// The seconds of the Transmit Timestamp, as the server puts them on the wire; the test sets them.
extern unsigned ntp_seconds;
/// The fraction of a second of the Transmit Timestamp; the test sets it.
extern unsigned ntp_fraction;
/// The bytes of the reply, `0` to `kNtpPacketSize`; the test sets them.
extern unsigned ntp_length;
/// The reply's leap indicator, `0` to `3`, where `3` is a server that has never been synchronized; the test sets it.
extern unsigned ntp_leap;
/// The reply's stratum, `0` to `255`, where `1` to `15` are synchronized servers; the test sets it.
extern unsigned ntp_stratum;
/// The reply's version, `0` to `7`, where `0` is no NTP packet; the test sets it.
extern unsigned ntp_version;
/// The reply's mode, `0` to `7`, where `4` is a server's reply to a client; the test sets it.
extern unsigned ntp_mode;
/// The size of a whole NTP packet: `48`, ending with the Transmit Timestamp.
constexpr unsigned kNtpPacketSize = 48;
/// The bytes of the Reference Identifier, which holds the kiss code at stratum 0: `4`.
constexpr std::size_t kReferenceBytes = 4;
/// The reply's Reference Identifier, as the server puts it on the wire; the test sets it.
extern std::array<u8, kReferenceBytes> ntp_reference;
/// Where the leap indicator starts in the first byte, above the version's 3 bits and the mode's 3 bits: `6`.
constexpr unsigned kLeapShift = 6;
/// Where the version starts in the first byte, above the mode's 3 bits: `3`.
constexpr unsigned kVersionShift = 3;
/// Where the stratum is in a packet: `1`.
constexpr unsigned kStratumOffset = 1;
/// Where the Reference Identifier starts in a packet: `12`.
constexpr unsigned kReferenceOffset = 12;
/// Where the seconds of the Transmit Timestamp start in a packet: `40`.
constexpr unsigned kTransmitSecondsOffset = 40;
/// Where the fraction of the Transmit Timestamp starts in a packet: `44`.
constexpr unsigned kTransmitFractionOffset = 44;
}  // namespace circle_clock_test

/// @brief Circle's socket, as `CNTPClient` uses it: every `Receive()` returns the test's reply.
class CSocket {
 public:
  /// @brief Makes the socket; nothing is connected.
  /// @param network Unused.
  /// @param protocol Unused.
  CSocket([[maybe_unused]] CNetSubSystem *network, [[maybe_unused]] int protocol) {}
  ~CSocket() = default;

  /// @brief Connects to the server, which always succeeds.
  /// @param address Unused.
  /// @param port Unused.
  /// @return `0`, success.
  int Connect([[maybe_unused]] const CIPAddress &address, [[maybe_unused]] u16 port) { return 0; }

  /// @brief Sends the client's request, which always succeeds.
  /// @param buffer Unused.
  /// @param length The request's bytes.
  /// @param flags Unused.
  /// @return @p length, all of it sent.
  int Send([[maybe_unused]] const void *buffer, unsigned length, [[maybe_unused]] int flags) { return static_cast<int>(length); }

  /// @brief Returns the test's reply: a packet with the leap indicator, the version, the mode, the stratum, the Reference Identifier and the Transmit Timestamp the test set, zeros elsewhere, cut to `ntp_length` bytes.
  /// @param buffer Where the reply goes.
  /// @param length The buffer's bytes; a buffer smaller than a whole packet gets nothing.
  /// @param flags Unused.
  /// @return The reply's bytes, `ntp_length`, or `0` for a buffer too small.
  int Receive(void *buffer, unsigned length, [[maybe_unused]] int flags) {
    using namespace circle_clock_test;
    if (length < kNtpPacketSize) {
      return 0;
    }
    std::memset(buffer, 0, kNtpPacketSize);
    auto *bytes = static_cast<u8 *>(buffer);
    bytes[0] = static_cast<u8>(ntp_leap << kLeapShift | ntp_version << kVersionShift | ntp_mode);
    bytes[kStratumOffset] = static_cast<u8>(ntp_stratum);
    std::memcpy(bytes + kReferenceOffset, ntp_reference.data(), kReferenceBytes);
    Put(bytes + kTransmitSecondsOffset, ntp_seconds);
    Put(bytes + kTransmitFractionOffset, ntp_fraction);
    return static_cast<int>(ntp_length);
  }

 private:
  /// @brief Writes a value in the byte order of the wire, most significant byte first.
  /// @param bytes Where the four bytes go.
  /// @param value The value.
  static void Put(u8 *bytes, unsigned value) {
    bytes[0] = static_cast<u8>(value >> 24U);
    bytes[1] = static_cast<u8>(value >> 16U);
    bytes[2] = static_cast<u8>(value >> 8U);
    bytes[3] = static_cast<u8>(value);
  }
};

#endif  // PRVSLY_PATCHES_CLOCK_STUBS_NET_SOCKET_H_
