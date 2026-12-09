/**
 * @file tcp_wire.hpp
 * @brief The peer's end of the wire in the TCP tests of Circle's integration.
 *
 * The TCP tests, `tests/circle/tcp_repeated_syn_test.cpp`,
 * `tests/circle/tcp_receive_window_test.cpp`,
 * `tests/circle/tcp_window_scale_test.cpp` and
 * `tests/circle/tcp_half_close_test.cpp`, and the socket test,
 * `tests/circle/socket_send_yield_test.cpp`, run Circle's real TCP code
 * against the fake network layer of `stubs/circle/net/networklayer.h`. This
 * header builds the segments a peer puts on the wire and reads the segments
 * the Pi sent, in the byte order and the header layout of Circle's
 * `lib/net/tcpconnection.cpp`, so each check reads what the peer on the other
 * side of the wire would see.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_PATCHES_CIRCLE_TCP_WIRE_HPP_
#define PRVSLY_PATCHES_CIRCLE_TCP_WIRE_HPP_

#include <circle/net/checksumcalculator.h>
#include <circle/net/in.h>
#include <circle/net/ipaddress.h>
#include <circle/net/netbuffer.h>
#include <circle/net/netconfig.h>
#include <circle/net/networklayer.h>
#include <circle/types.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <optional>
#include <vector>

namespace prvsly::test::tcp_wire {

/// @name The flags of a TCP header
/// In the order Circle's `tcpconnection.cpp` reads the 16 bits that hold them
/// and the data offset, without swapping their bytes.
/// @{
constexpr u16 kFlagFin = 1U << 8U;     ///< No more data from the sender.
constexpr u16 kFlagSyn = 1U << 9U;     ///< Synchronize sequence numbers.
constexpr u16 kFlagReset = 1U << 10U;  ///< Reset the connection.
constexpr u16 kFlagAck = 1U << 12U;    ///< The acknowledgment number is valid.
/// The flags `Wire::TakeSent()` keeps of a sent segment: FIN, SYN, RST and ACK.
/// PSH, which Circle sets on the last segment of each `Send()`, is left out.
constexpr u16 kFlagsRead = kFlagFin | kFlagSyn | kFlagReset | kFlagAck;
/// @}

/// @name The layout of a TCP header
/// @{
constexpr unsigned kDataOffsetShift = 4;     ///< Where the data offset starts in the 16 bits of offset and flags.
constexpr unsigned kDataOffsetMask = 0x0FU;  ///< The four bits of the data offset, after `kDataOffsetShift`.
constexpr unsigned kHeaderWords = 5;         ///< The data offset of a header without options, in 32 bit words.
constexpr unsigned kHeaderWordsWithMss = 6;  ///< The data offset of a header with the MSS option, in 32 bit words.
/// The data offset of a header with the MSS option, a NOP and the window scale option, in 32 bit words.
constexpr unsigned kHeaderWordsWithScale = 7;
constexpr unsigned kWordBytes = 4;           ///< Bytes in a 32 bit word.
constexpr u8 kOptionMss = 2;                 ///< The option kind of the MSS.
constexpr u8 kOptionMssLength = 4;           ///< The length of the MSS option, in bytes.
constexpr u8 kOptionEnd = 0;                 ///< The option kind that ends the list.
constexpr u8 kOptionNop = 1;                 ///< The option kind that only pads, one byte long.
constexpr u8 kOptionWindowScale = 3;         ///< The option kind of the window scale (RFC 7323).
constexpr u8 kOptionWindowScaleLength = 3;   ///< The length of the window scale option, in bytes.
constexpr unsigned kOptionHeaderBytes = 2;   ///< The kind and length bytes that start an option other than a NOP.
constexpr unsigned kByteShift = 8;           ///< Bits in a byte.
constexpr unsigned kByteMask = 0xFFU;        ///< The low byte of a value.
constexpr unsigned kHalfWordShift = 16;      ///< Bits in a 16 bit half of a 32 bit value.
/// @}

constexpr u16 kPeerWindow = 8192;  ///< The window the peer advertises, in bytes.
constexpr u16 kPeerMss = 1460;     ///< The MSS option of the peer's SYNs, in bytes.

/// The time of the timer stub's clock when a test opens its connections, in seconds; their initial sequence
/// numbers come from it.
constexpr unsigned kClockSeconds = 1000;
/// The tick of the timer stub's clock when a test opens its connections.
constexpr unsigned kClockTicks = 10;

/// @brief A TCP header as it lies on the wire, with the 16 bits of data offset
/// and flags in Circle's order (`TTCPHeader` in `tcpconnection.cpp`).
struct WireHeader {
  u16 source_port = 0;                   ///< The sender's port, big endian; default `0`.
  u16 destination_port = 0;              ///< The receiver's port, big endian; default `0`.
  u32 sequence = 0;                      ///< The sequence number, big endian; default `0`.
  u32 acknowledgment = 0;                ///< The acknowledgment number, big endian; default `0`.
  u16 offset_flags = 0;                  ///< The data offset and the flags, in Circle's order; default `0`.
  u16 window = 0;                        ///< The window, big endian; default `0`.
  u16 checksum = 0;                      ///< The checksum, as `CChecksumCalculator` gives it; default `0`.
  u16 urgent = 0;                        ///< The urgent pointer; always `0`, the default.
  /// The MSS option of a SYN, and after it a NOP and the window scale option where the SYN carries one; unused in
  /// other segments; default all `0`.
  std::array<u8, 2 * kWordBytes> options{};
};

/// @brief The part of a sent segment a test looks at.
struct Segment {
  u16 flags = 0;           ///< Its flags, `kFlag...` ored, only those of `kFlagsRead`; default `0`.
  u32 sequence = 0;        ///< Its sequence number; default `0`.
  u32 acknowledgment = 0;  ///< Its acknowledgment number; default `0`.
  u32 data_length = 0;     ///< The bytes of data after its header; default `0`.
  u16 window = 0;          ///< The window field, as it lies in the header, unscaled; default `0`.
  std::optional<u8> window_shift{};  ///< The shift count of its window scale option; none without one, the default.
};

/// @brief What the peer's segments advertise of its receive window.
struct PeerWindow {
  u16 window = kPeerWindow;  ///< The window field of each segment; default `kPeerWindow`.
  /// The shift count of the window scale option of its SYN; none, the default, for a SYN without the option.
  std::optional<u8> window_shift{};
};

/// @brief The fixed addresses of the tests.
struct Addresses {
  std::array<u8, IP_ADDRESS_SIZE> own{10, 0, 0, 159};  ///< The Pi's address, `10.0.0.159`.
  std::array<u8, IP_ADDRESS_SIZE> peer{10, 0, 0, 77};  ///< The peers' address, `10.0.0.77`; the peers differ by port.
};

/// @brief Swaps the bytes of a 16 bit value, between host and wire order.
/// @param value The value.
/// @return The value with its bytes swapped.
inline u16 Swap16(u16 value) { return static_cast<u16>((value << kByteShift) | (value >> kByteShift)); }

/// @brief Swaps the bytes of a 32 bit value, between host and wire order.
/// @param value The value.
/// @return The value with its bytes swapped.
inline u32 Swap32(u32 value) {
  return (static_cast<u32>(Swap16(static_cast<u16>(value))) << kHalfWordShift) |
         Swap16(static_cast<u16>(value >> kHalfWordShift));
}

/// @brief The Pi's network configuration and the fake network layer, seen from
/// the peer's end of the wire.
class Wire {
 public:
  /// @brief Makes the wire with the Pi's address set and nothing on it.
  Wire() { m_Config.SetIPAddress(m_Addresses.own.data()); }

  /// @brief The Pi's network configuration, for Circle's transport layer or a
  /// connection.
  /// @return The configuration; only its address is set.
  CNetConfig *Config() { return &m_Config; }

  /// @brief The fake network layer, for Circle's transport layer or a
  /// connection.
  /// @return The layer, which holds the segments the peer put on the wire and
  /// the ones the Pi sent.
  CNetworkLayer *Layer() { return &m_Layer; }

  /// @brief The peer's address.
  /// @return The address, `Addresses::peer`.
  CIPAddress Peer() const { return CIPAddress(m_Addresses.peer.data()); }

  /// @brief Puts a segment from the peer to the Pi on the wire.
  ///
  /// A SYN carries the MSS option `kPeerMss`, as a client's SYN does, and a
  /// window scale option where `peer_window` has a shift count; every segment
  /// advertises the window field of `peer_window`.
  /// @param source_port The peer's port.
  /// @param destination_port The Pi's port.
  /// @param flags The segment's flags, `kFlag...` ored.
  /// @param sequence The segment's sequence number.
  /// @param acknowledgment The segment's acknowledgment number; `0` when
  /// `kFlagAck` is not set.
  /// @param data The data after the header; default none.
  /// @param peer_window The window the segment advertises; default `kPeerWindow`, and no window scale option.
  void Deliver(u16 source_port, u16 destination_port, u16 flags, u32 sequence, u32 acknowledgment,
               const std::vector<u8> &data = {}, const PeerWindow &peer_window = {}) {
    const bool has_mss = (flags & kFlagSyn) != 0;
    const bool has_scale = has_mss && peer_window.window_shift.has_value();
    const unsigned words = has_scale ? kHeaderWordsWithScale : (has_mss ? kHeaderWordsWithMss : kHeaderWords);
    WireHeader header;
    header.source_port = Swap16(source_port);
    header.destination_port = Swap16(destination_port);
    header.sequence = Swap32(sequence);
    header.acknowledgment = Swap32(acknowledgment);
    header.offset_flags = static_cast<u16>((words << kDataOffsetShift) | flags);
    header.window = Swap16(peer_window.window);
    if (has_mss) {
      header.options = {kOptionMss, kOptionMssLength, static_cast<u8>(kPeerMss >> kByteShift),
                        static_cast<u8>(kPeerMss & kByteMask)};
    }
    if (has_scale) {
      header.options.at(kWordBytes) = kOptionNop;
      header.options.at(kWordBytes + 1) = kOptionWindowScale;
      header.options.at(kWordBytes + 2) = kOptionWindowScaleLength;
      header.options.at(kWordBytes + 3) = peer_window.window_shift.value();
    }
    const unsigned header_length = words * kWordBytes;
    std::vector<u8> segment(header_length);
    const CIPAddress peer = Peer();
    const CIPAddress own(m_Addresses.own.data());
    std::memcpy(segment.data(), &header, header_length);
    segment.insert(segment.end(), data.begin(), data.end());
    CChecksumCalculator checksum(peer, own, IPPROTO_TCP);
    header.checksum = checksum.Calculate(segment.data(), static_cast<unsigned>(segment.size()));
    std::memcpy(segment.data() + offsetof(WireHeader, checksum), &header.checksum, sizeof header.checksum);
    m_Layer.Deliver(peer, own, new CNetBuffer(CNetBuffer::Receive, segment.size(), segment.data()));
  }

  /// @brief Reads the segments the Pi sent since the last call.
  /// @return The segments in the order they were sent.
  std::vector<Segment> TakeSent() {
    std::vector<Segment> segments;
    for (const CNetworkLayer::TSent &sent : m_Layer.TakeSent()) {
      WireHeader header;
      std::memcpy(&header, sent.bytes.data(), std::min(sizeof header, sent.bytes.size()));
      const unsigned header_length = ((header.offset_flags >> kDataOffsetShift) & kDataOffsetMask) * kWordBytes;
      segments.push_back({static_cast<u16>(header.offset_flags & kFlagsRead), Swap32(header.sequence),
                          Swap32(header.acknowledgment), static_cast<u32>(sent.bytes.size() - header_length),
                          Swap16(header.window), WindowShift(sent.bytes, header_length)});
    }
    return segments;
  }

 private:
  /// @brief Reads the shift count of a sent segment's window scale option.
  /// @param bytes The segment, header and data.
  /// @param header_length The length of its header, options included, in bytes.
  /// @return The shift count; none where the options hold no window scale option.
  static std::optional<u8> WindowShift(const std::vector<u8> &bytes, unsigned header_length) {
    std::size_t index = sizeof(WireHeader) - sizeof(WireHeader::options);
    while (index < header_length && index < bytes.size()) {
      const u8 kind = bytes.at(index);
      if (kind == kOptionEnd) {
        break;
      }
      if (kind == kOptionNop) {
        ++index;
        continue;
      }
      if (index + kOptionHeaderBytes >= bytes.size()) {
        break;
      }
      const u8 length = bytes.at(index + 1);
      if (kind == kOptionWindowScale && length == kOptionWindowScaleLength) {
        return bytes.at(index + kOptionHeaderBytes);
      }
      if (length < kOptionHeaderBytes) {
        break;
      }
      index += length;
    }
    return std::nullopt;
  }

  Addresses m_Addresses;   ///< The addresses of the Pi and the peers.
  CNetConfig m_Config;     ///< The Pi's network configuration; only its address is set.
  CNetworkLayer m_Layer;   ///< The fake network layer, the wire to the peers.
};

/// @brief Whether any of the segments has a flag.
/// @param segments The segments.
/// @param flag The flag, one of `kFlag...`.
/// @return `true` when one of the segments has it.
inline bool AnyHas(const std::vector<Segment> &segments, u16 flag) {
  for (const Segment &segment : segments) {
    if ((segment.flags & flag) != 0) {
      return true;
    }
  }
  return false;
}

}  // namespace prvsly::test::tcp_wire

#endif  // PRVSLY_PATCHES_CIRCLE_TCP_WIRE_HPP_
