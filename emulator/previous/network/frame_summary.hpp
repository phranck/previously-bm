/**
 * @file frame_summary.hpp
 * @brief What an Ethernet frame between the NeXT and SLiRP is, in a few
 *        words for the log.
 *
 * `slirp_calls.cpp` names the first frames each way after each start of
 * SLiRP with it, so a start that stops on its network shows which side
 * stopped sending. Pure, so `network_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_NETWORK_FRAME_SUMMARY_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_NETWORK_FRAME_SUMMARY_HPP_

#include "core/text/text_line.hpp"

#include <cstdint>
#include <span>

namespace prvsly {

/** @brief Whom an Ethernet frame is for, by its destination address. */
enum class FrameDestination : std::uint8_t {
  kUnicast,    ///< One station; the default, and a frame too short to say.
  kMulticast,  ///< A group: the first byte's lowest bit is set.
  kBroadcast,  ///< Every station: all six bytes are `0xFF`.
};

/** @brief The fields of a frame the log names. */
struct FrameSummary {
  /// Whom it is for; `FrameDestination::kUnicast` by default.
  FrameDestination destination = FrameDestination::kUnicast;
  /// Whether the frame holds its Ethernet header, `kEthernetHeader` bytes;
  /// `false` by default, and then every field below keeps its default.
  bool has_header = false;
  /// Its type, `0x0000` to `0xFFFF`, such as `kEtherTypeIpv4`; `0` by
  /// default.
  unsigned ether_type = 0;
  /// Whether it holds an IPv4 header of at least `kIpHeaderMin` bytes;
  /// `false` by default, and then the fields below keep their defaults.
  bool has_ip_header = false;
  /// The IPv4 protocol, `0` to `255`, such as `kProtocolUdp`; `0` by default.
  unsigned protocol = 0;
  /// Whether it is a later fragment of an IPv4 packet, which has no UDP or
  /// TCP header; `false` by default.
  bool later_fragment = false;
  /// Whether it holds the ports of a UDP or TCP header; `false` by default,
  /// and then both ports are `0`.
  bool has_ports = false;
  /// The UDP or TCP source port, `0` to `65535`; `0` by default.
  unsigned source_port = 0;
  /// The UDP or TCP destination port, `0` to `65535`; `0` by default.
  unsigned destination_port = 0;
};

/**
 * @brief Reads what a frame is.
 * @param frame An Ethernet frame, any length; a field it is too short for
 *        keeps its default.
 * @return Its summary.
 */
[[nodiscard]] FrameSummary SummaryOf(std::span<const std::uint8_t> frame);

/**
 * @brief Writes a summary into a log line, such as `"broadcast, UDP 68 to
 *        67"`, `"ARP"`, `"TCP, a later fragment"` or `"type 0x86DD"`.
 * @param line The line; the words are appended.
 * @param summary The frame's summary.
 */
void Describe(TextLine &line, const FrameSummary &summary);

}  // namespace prvsly

#endif  // PRVSLY_EMULATOR_PREVIOUS_NETWORK_FRAME_SUMMARY_HPP_
