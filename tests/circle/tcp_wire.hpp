/**
 * @file tcp_wire.hpp
 * @brief The peer's end of the wire in the TCP tests of Circle's integration.
 *
 * The TCP tests, `tests/circle/tcp_*_test.cpp`, run Circle's real TCP code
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
constexpr unsigned kWordBytes = 4;           ///< Bytes in a 32 bit word.
constexpr u8 kOptionMss = 2;                 ///< The option kind of the MSS.
constexpr u8 kOptionMssLength = 4;           ///< The length of the MSS option, in bytes.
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
  std::array<u8, kWordBytes> options{};  ///< The MSS option of a SYN; unused in other segments; default all `0`.
};

/// @brief What a segment from the peer carries besides the numbers of its header.
struct Extras {
  /// The MSS option a SYN carries, in bytes; `std::nullopt` for a SYN without the option, which leaves the Pi at the
  /// MSS of RFC 1122 section 4.2.2.6. Default `kPeerMss`, as a client's SYN carries one. Other segments carry none.
  std::optional<u16> mss = kPeerMss;
  std::vector<u8> data;  ///< The bytes after the header; none by default.
};

/// @brief The part of a sent segment a test looks at.
struct Segment {
  u16 flags = 0;           ///< Its flags, `kFlag...` ored, only those of `kFlagsRead`; default `0`.
  u32 sequence = 0;        ///< Its sequence number; default `0`.
  u32 acknowledgment = 0;  ///< Its acknowledgment number; default `0`.
  u32 data_length = 0;     ///< The bytes of data after its header; default `0`.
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
  /// A SYN carries the MSS option of `extras`, `kPeerMss` unless it says
  /// otherwise, as a client's SYN does; every segment advertises
  /// `kPeerWindow`.
  /// @param source_port The peer's port.
  /// @param destination_port The Pi's port.
  /// @param flags The segment's flags, `kFlag...` ored.
  /// @param sequence The segment's sequence number.
  /// @param acknowledgment The segment's acknowledgment number; `0` when
  /// `kFlagAck` is not set.
  /// @param extras The MSS option of a SYN and the data after the header; by
  /// default `kPeerMss` and no data.
  void Deliver(u16 source_port, u16 destination_port, u16 flags, u32 sequence, u32 acknowledgment,
               const Extras &extras = {}) {
    const bool has_mss = (flags & kFlagSyn) != 0 && extras.mss.has_value();
    const unsigned words = has_mss ? kHeaderWordsWithMss : kHeaderWords;
    WireHeader header;
    header.source_port = Swap16(source_port);
    header.destination_port = Swap16(destination_port);
    header.sequence = Swap32(sequence);
    header.acknowledgment = Swap32(acknowledgment);
    header.offset_flags = static_cast<u16>((words << kDataOffsetShift) | flags);
    header.window = Swap16(kPeerWindow);
    if (has_mss) {
      header.options = {kOptionMss, kOptionMssLength, static_cast<u8>(*extras.mss >> kByteShift),
                        static_cast<u8>(*extras.mss & kByteMask)};
    }
    const unsigned header_length = words * kWordBytes;
    std::vector<u8> segment(header_length + extras.data.size());
    const CIPAddress peer = Peer();
    const CIPAddress own(m_Addresses.own.data());
    std::memcpy(segment.data(), &header, header_length);
    std::memcpy(segment.data() + header_length, extras.data.data(), extras.data.size());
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
      std::memcpy(&header, sent.bytes.data(), sizeof header);
      const unsigned header_length = ((header.offset_flags >> kDataOffsetShift) & kDataOffsetMask) * kWordBytes;
      segments.push_back({static_cast<u16>(header.offset_flags & kFlagsRead), Swap32(header.sequence),
                          Swap32(header.acknowledgment), static_cast<u32>(sent.bytes.size() - header_length)});
    }
    return segments;
  }

 private:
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
