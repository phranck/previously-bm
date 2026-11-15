/**
 * @file frame_layout.hpp
 * @brief Where an Ethernet frame keeps the fields the NeXT's network reads:
 *        its type, and its IPv4 packet's header.
 *
 * `rip_family.cpp` finds RIP packets by them, and `frame_summary.cpp` names
 * frames in the log by them. Header only and pure.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_NETWORK_FRAME_LAYOUT_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_NETWORK_FRAME_LAYOUT_HPP_

#include "core/memory/span_at.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly {

/// An Ethernet address's bytes: `6`, the frame's destination first, from
/// byte `0`.
inline constexpr std::size_t kEthernetAddressBytes = 6;
/// An Ethernet frame's header: `14` bytes, the two addresses and the type.
inline constexpr std::size_t kEthernetHeader = 14;
/// Where its type is: byte `12`.
inline constexpr std::size_t kEtherTypeAt = 12;
/// The type of IPv4: `0x0800`.
inline constexpr unsigned kEtherTypeIpv4 = 0x0800;
/// The type of ARP: `0x0806`.
inline constexpr unsigned kEtherTypeArp = 0x0806;
/// The shortest IPv4 header: `20` bytes.
inline constexpr std::size_t kIpHeaderMin = 20;
/// The header's length, in words, in its first byte's low bits: `0x0F`.
inline constexpr unsigned kIhlMask = 0x0FU;
/// The bytes of the header's words: `4`.
inline constexpr std::size_t kWordBytes = 4;
/// Where an IPv4 packet's total length is: byte `2`.
inline constexpr std::size_t kIpLengthAt = 2;
/// Where its flags and fragment offset are: byte `6`.
inline constexpr std::size_t kIpFragmentAt = 6;
/// The fragment offset in them: the low `13` bits, `0x1FFF`. A packet whose
/// offset is not `0` is a later fragment, without the UDP or TCP header.
inline constexpr unsigned kFragmentOffsetMask = 0x1FFFU;
/// Where its protocol is: byte `9`.
inline constexpr std::size_t kIpProtocolAt = 9;
/// TCP's protocol number: `6`.
inline constexpr unsigned kProtocolTcp = 6;
/// UDP's protocol number: `17`.
inline constexpr unsigned kProtocolUdp = 17;
/// A UDP header: `8` bytes, its source port first, from byte `0`, and its
/// destination port from byte `2`; a TCP header begins the same way.
inline constexpr std::size_t kUdpHeader = 8;
/// Where a UDP or TCP header's destination port is: byte `2`.
inline constexpr std::size_t kDestinationPortAt = 2;
/// A byte's bits: `8`.
inline constexpr unsigned kBitsPerByte = 8;

/**
 * @brief A 16-bit big endian number, as every field above is sent.
 * @param bytes The bytes.
 * @param at Where it begins; it and the byte after it are read, and both
 *        must lie in `bytes` (`At()` stops the program otherwise).
 * @return The number, `0` to `0xFFFF`.
 */
inline unsigned BigEndian16(std::span<const std::uint8_t> bytes, std::size_t at) {
  return (static_cast<unsigned>(At(bytes, at)) << kBitsPerByte) | At(bytes, at + 1);
}

/**
 * @brief The length of an IPv4 header.
 * @param ip The IPv4 packet; its first byte must be there.
 * @return The bytes its first byte gives, `0` to `60`; below `kIpHeaderMin`
 *         the packet is broken.
 */
inline std::size_t IpHeaderBytes(std::span<const std::uint8_t> ip) {
  return (At(ip, 0) & kIhlMask) * kWordBytes;
}

}  // namespace prvsly

#endif  // PRVSLY_EMULATOR_PREVIOUS_NETWORK_FRAME_LAYOUT_HPP_
