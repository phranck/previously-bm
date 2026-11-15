/**
 * @file frame_summary.cpp
 * @brief What an Ethernet frame is, for the log: see `frame_summary.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/network/frame_summary.hpp"

#include "core/memory/span_at.hpp"
#include "emulator/previous/network/frame_layout.hpp"

#include <algorithm>
#include <cstddef>

namespace prvsly {

namespace {

/// The bit of a destination's first byte that makes it a group: `0x01`.
constexpr std::uint8_t kGroupBit = 0x01U;
/// Every bit of a broadcast destination's bytes: `0xFF`.
constexpr std::uint8_t kAllBits = 0xFFU;
/// The digits of an Ethernet type in hexadecimal: `4`.
constexpr unsigned kEtherTypeDigits = 4;
/// A port's bytes: `2`.
constexpr std::size_t kPortBytes = 2;
/// The bytes of a UDP or TCP header that hold both ports: `4`, the
/// destination port's and those before it.
constexpr std::size_t kPortsEnd = kDestinationPortAt + kPortBytes;

/**
 * @brief Whom a frame is for.
 * @param destination The frame's destination address, `kEthernetAddressBytes`
 *        bytes.
 * @return `FrameDestination::kBroadcast` where every byte is `kAllBits`,
 *         `FrameDestination::kMulticast` where the first has `kGroupBit`, and
 *         `FrameDestination::kUnicast` otherwise.
 */
FrameDestination DestinationOf(std::span<const std::uint8_t> destination) {
  if (std::ranges::all_of(destination, [](std::uint8_t byte) { return byte == kAllBits; })) {
    return FrameDestination::kBroadcast;
  }
  return (At(destination, 0) & kGroupBit) != 0 ? FrameDestination::kMulticast : FrameDestination::kUnicast;
}

/**
 * @brief Reads the IPv4 packet's protocol and ports into a summary.
 * @param ip The frame's bytes after its Ethernet header; too short for an
 *        IPv4 header of `kIpHeaderMin` bytes, it leaves the summary alone.
 * @param summary The summary; its IPv4 fields are written.
 */
void ReadIp(std::span<const std::uint8_t> ip, FrameSummary &summary) {
  if (ip.size() < kIpHeaderMin) {
    return;
  }
  const std::size_t header = IpHeaderBytes(ip);
  if (header < kIpHeaderMin) {
    return;
  }
  summary.has_ip_header = true;
  summary.protocol = At(ip, kIpProtocolAt);
  summary.later_fragment = (BigEndian16(ip, kIpFragmentAt) & kFragmentOffsetMask) != 0;
  const bool carries_ports = summary.protocol == kProtocolUdp || summary.protocol == kProtocolTcp;
  if (!carries_ports || summary.later_fragment || ip.size() < header + kPortsEnd) {
    return;
  }
  summary.has_ports = true;
  summary.source_port = BigEndian16(ip, header);
  summary.destination_port = BigEndian16(ip, header + kDestinationPortAt);
}

/**
 * @brief Writes an IPv4 packet's protocol, and its ports or that it is a
 *        later fragment.
 * @param line The line; the words are appended.
 * @param summary The frame's summary, with `has_ip_header` set.
 */
void DescribeIp(TextLine &line, const FrameSummary &summary) {
  if (summary.protocol == kProtocolUdp) {
    line << "UDP";
  } else if (summary.protocol == kProtocolTcp) {
    line << "TCP";
  } else {
    line << "IPv4 protocol " << summary.protocol;
  }
  if (summary.later_fragment) {
    line << ", a later fragment";
  } else if (summary.has_ports) {
    line << ' ' << summary.source_port << " to " << summary.destination_port;
  }
}

}  // namespace

FrameSummary SummaryOf(std::span<const std::uint8_t> frame) {
  FrameSummary summary;
  if (frame.size() < kEthernetHeader) {
    return summary;
  }
  summary.has_header = true;
  summary.destination = DestinationOf(frame.first(kEthernetAddressBytes));
  summary.ether_type = BigEndian16(frame, kEtherTypeAt);
  if (summary.ether_type == kEtherTypeIpv4) {
    ReadIp(frame.subspan(kEthernetHeader), summary);
  }
  return summary;
}

void Describe(TextLine &line, const FrameSummary &summary) {
  if (!summary.has_header) {
    line << "shorter than its header";
    return;
  }
  if (summary.destination == FrameDestination::kBroadcast) {
    line << "broadcast, ";
  } else if (summary.destination == FrameDestination::kMulticast) {
    line << "multicast, ";
  }
  if (summary.ether_type == kEtherTypeArp) {
    line << "ARP";
  } else if (summary.ether_type != kEtherTypeIpv4) {
    line << "type 0x" << Hex{.value = summary.ether_type, .digits = kEtherTypeDigits};
  } else if (summary.has_ip_header) {
    DescribeIp(line, summary);
  } else {
    line << "IPv4, its header cut short";
  }
}

}  // namespace prvsly
