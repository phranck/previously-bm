//
// network_test.cpp
//
// Tests what the NeXT's network works out without SLiRP
// (emulator/previous/network/rip_family.hpp, rpc_record.hpp): a RIP packet
// from SLiRP gets RIP's family for IP and a checksum that is right, unless
// the C library's family is RIP's already, the packet is no RIP packet, it
// is too short, or it has no checksum; a checksum of 0 sent as 0xFFFF; the
// UDP checksum's sum over an odd length and with carries; what a frame is,
// for the log (frame_summary.hpp), down to frames too short for each of
// their headers and later fragments without ports; and an RPC record's
// length, once its mark has arrived.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/network/frame_summary.hpp"
#include "emulator/previous/network/rip_family.hpp"
#include "emulator/previous/network/rpc_record.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace {

using prvsly::test::Check;

constexpr unsigned kCircleFamily = 1;         ///< AF_INET in Circle's C library.
constexpr std::size_t kIpAt = 14;             ///< Where the IP packet begins in the frame.
constexpr std::size_t kUdpAt = kIpAt + 20;    ///< Where the UDP packet begins.
constexpr std::size_t kFamilyAt = kUdpAt + 12;  ///< Where the route's family is.
constexpr std::size_t kChecksumAt = kUdpAt + 6;  ///< Where the UDP checksum is.
constexpr std::size_t kAddressAt = kFamilyAt + 4;  ///< Where the route's address is.

/**
 * @brief A frame with a RIP packet, as SLiRP sends it: one route, of family 1.
 * @param port The UDP source port.
 * @return The frame.
 */
std::vector<std::uint8_t> RipFrame(unsigned port) {
  std::vector<std::uint8_t> frame(kIpAt + 20 + 8 + 4 + 20, 0);
  frame.at(12) = 0x08;  // IPv4
  frame.at(kIpAt) = 0x45;  // version 4, 20 bytes of header
  const std::size_t ip_length = frame.size() - kIpAt;
  frame.at(kIpAt + 2) = static_cast<std::uint8_t>(ip_length >> 8U);
  frame.at(kIpAt + 3) = static_cast<std::uint8_t>(ip_length);
  frame.at(kIpAt + 9) = 17;  // UDP
  const std::array<std::uint8_t, 8> addresses{10, 0, 2, 2, 10, 0, 2, 255};
  std::copy(addresses.begin(), addresses.end(), frame.begin() + kIpAt + 12);
  frame.at(kUdpAt) = static_cast<std::uint8_t>(port >> 8U);
  frame.at(kUdpAt + 1) = static_cast<std::uint8_t>(port);
  frame.at(kUdpAt + 3) = 208;  // to port 520
  const std::size_t udp_length = ip_length - 20;
  frame.at(kUdpAt + 5) = static_cast<std::uint8_t>(udp_length);
  frame.at(kChecksumAt) = 0x12;  // a checksum, made right below
  frame.at(kUdpAt + 8) = 2;      // a response
  frame.at(kUdpAt + 9) = 1;      // RIP 1
  frame.at(kFamilyAt + 1) = static_cast<std::uint8_t>(kCircleFamily);
  frame.at(kFamilyAt + 19) = 1;  // metric 1
  return frame;
}

/**
 * @brief The family of the frame's first route.
 * @param frame The frame.
 * @return The family.
 */
unsigned Family(const std::vector<std::uint8_t> &frame) {
  return (static_cast<unsigned>(frame.at(kFamilyAt)) << 8U) | frame.at(kFamilyAt + 1);
}

void TestRipFamily() {
  const char *name = "RIP family";
  std::vector<std::uint8_t> frame = RipFrame(520);
  prvsly::FixRipFamily(frame, kCircleFamily);
  Check(Family(frame) == prvsly::kRipFamilyInet, name, "a route gets RIP's family for IP");
  Check(prvsly::UdpChecksumSum(std::span{frame}.subspan(kIpAt)) == 0xFFFF, name, "and the checksum is right again");
  std::vector<std::uint8_t> bsd = RipFrame(520);
  prvsly::FixRipFamily(bsd, prvsly::kRipFamilyInet);
  Check(bsd == RipFrame(520), name, "a C library with RIP's family changes nothing");
  std::vector<std::uint8_t> other = RipFrame(521);
  prvsly::FixRipFamily(other, kCircleFamily);
  Check(other == RipFrame(521), name, "a packet from another port is left alone");
  std::vector<std::uint8_t> none = RipFrame(520);
  none.at(kChecksumAt) = 0;
  prvsly::FixRipFamily(none, kCircleFamily);
  Check(Family(none) == prvsly::kRipFamilyInet && none.at(kChecksumAt) == 0 && none.at(kChecksumAt + 1) == 0, name,
        "a packet without a checksum gets none");
  std::vector<std::uint8_t> short_frame = RipFrame(520);
  short_frame.resize(kUdpAt + 4);
  const std::vector<std::uint8_t> as_it_was = short_frame;
  prvsly::FixRipFamily(short_frame, kCircleFamily);
  Check(short_frame == as_it_was, name, "a frame too short is left alone");

  // A route's address that brings the packet's sum to 0xFFFF, so that its
  // checksum works out to 0.
  std::vector<std::uint8_t> fixed = RipFrame(520);
  fixed.at(kFamilyAt + 1) = static_cast<std::uint8_t>(prvsly::kRipFamilyInet);
  fixed.at(kChecksumAt) = 0;
  const unsigned missing = 0xFFFFU - prvsly::UdpChecksumSum(std::span{fixed}.subspan(kIpAt));
  std::vector<std::uint8_t> zero = RipFrame(520);
  zero.at(kAddressAt) = static_cast<std::uint8_t>(missing >> 8U);
  zero.at(kAddressAt + 1) = static_cast<std::uint8_t>(missing);
  prvsly::FixRipFamily(zero, kCircleFamily);
  Check(zero.at(kChecksumAt) == 0xFF && zero.at(kChecksumAt + 1) == 0xFF, name,
        "a checksum of 0 is sent as 0xFFFF, since 0 says there is none");
}

void TestChecksumSum() {
  const char *name = "UDP checksum";
  // A 20 byte IP header between all-ones addresses, and 9 bytes of UDP
  // ending in 1.
  std::vector<std::uint8_t> packet(29, 0);
  packet.at(0) = 0x45;
  std::fill_n(packet.begin() + 12, 8, std::uint8_t{0xFF});
  packet.back() = 1;
  // 4 x 0xFFFF + 17 + 9 + 0x0100 is 0x40116, which folds to 0x0116 + 4.
  Check(prvsly::UdpChecksumSum(packet) == 0x011A, name,
        "an odd last byte is a word's high byte, and the carries fold back");
}

constexpr unsigned kBootpClient = 68;  ///< The port a BOOTP request comes from.
constexpr unsigned kBootpServer = 67;  ///< The port it goes to.
constexpr std::size_t kPortsAt = kIpAt + 20;  ///< Where the UDP or TCP ports begin, after 20 bytes of IP header.

/**
 * @brief A frame like the NeXT's BOOTP request: to every station, IPv4,
 *        `20` bytes of header, and a UDP header from `kBootpClient` to
 *        `kBootpServer`.
 * @return The frame, `kPortsAt` and `8` bytes.
 */
std::vector<std::uint8_t> BootpFrame() {
  std::vector<std::uint8_t> frame(kPortsAt + 8, 0);
  std::fill_n(frame.begin(), 6, std::uint8_t{0xFF});  // to every station
  frame.at(12) = 0x08;     // IPv4
  frame.at(kIpAt) = 0x45;  // version 4, 20 bytes of header
  frame.at(kIpAt + 9) = 17;  // UDP
  frame.at(kPortsAt + 1) = static_cast<std::uint8_t>(kBootpClient);
  frame.at(kPortsAt + 3) = static_cast<std::uint8_t>(kBootpServer);
  return frame;
}

/**
 * @brief The words a summary is written as.
 * @param frame The frame.
 * @return What `prvsly::Describe()` writes for it.
 */
std::string Words(const std::vector<std::uint8_t> &frame) {
  prvsly::TextLine line;
  prvsly::Describe(line, prvsly::SummaryOf(frame));
  return std::string{line.View()};
}

void TestFrameSummary() {
  const char *name = "frame summary";
  const prvsly::FrameSummary bootp = prvsly::SummaryOf(BootpFrame());
  Check(bootp.has_header && bootp.destination == prvsly::FrameDestination::kBroadcast && bootp.ether_type == 0x0800 &&
            bootp.has_ip_header && bootp.protocol == 17 && !bootp.later_fragment && bootp.has_ports &&
            bootp.source_port == kBootpClient && bootp.destination_port == kBootpServer,
        name, "a BOOTP request is a broadcast, UDP from its client's port to its server's");
  Check(Words(BootpFrame()) == "broadcast, UDP 68 to 67", name, "and the log names it so");

  std::vector<std::uint8_t> unicast = BootpFrame();
  const std::array<std::uint8_t, 6> next_address{0x00, 0x00, 0x0F, 0x12, 0x34, 0x56};
  std::copy(next_address.begin(), next_address.end(), unicast.begin());
  unicast.at(kIpAt + 9) = 6;  // TCP
  const prvsly::FrameSummary tcp = prvsly::SummaryOf(unicast);
  Check(tcp.destination == prvsly::FrameDestination::kUnicast && tcp.protocol == 6 && tcp.has_ports, name,
        "a frame for one station, TCP, with its ports");
  std::vector<std::uint8_t> group = BootpFrame();
  group.at(5) = 0xFE;  // not every station any more, but still a group
  Check(prvsly::SummaryOf(group).destination == prvsly::FrameDestination::kMulticast, name,
        "a frame whose first byte has its lowest bit set is for a group");

  std::vector<std::uint8_t> arp = BootpFrame();
  arp.at(13) = 0x06;  // ARP
  const prvsly::FrameSummary arp_summary = prvsly::SummaryOf(arp);
  Check(arp_summary.ether_type == 0x0806 && !arp_summary.has_ip_header && !arp_summary.has_ports, name,
        "ARP has no IPv4 header and no ports");
  std::vector<std::uint8_t> other = BootpFrame();
  other.at(12) = 0x86;
  other.at(13) = 0xDD;  // IPv6
  Check(Words(other) == "broadcast, type 0x86DD", name, "any other type is named by its number");

  std::vector<std::uint8_t> later = BootpFrame();
  later.at(kIpAt + 6) = 0x20;  // more fragments follow, which says nothing of this one
  Check(prvsly::SummaryOf(later).has_ports, name, "a first fragment has its ports");
  later.at(kIpAt + 7) = 0xB9;  // offset 185 words
  const prvsly::FrameSummary fragment = prvsly::SummaryOf(later);
  Check(fragment.later_fragment && !fragment.has_ports && fragment.source_port == 0, name,
        "a later fragment has no ports, its first bytes are data");
  Check(Words(later) == "broadcast, UDP, a later fragment", name, "and the log says so");

  std::vector<std::uint8_t> options = BootpFrame();
  options.at(kIpAt) = 0x46;  // 24 bytes of header
  options.insert(options.begin() + static_cast<std::ptrdiff_t>(kPortsAt), 4, std::uint8_t{0});
  const prvsly::FrameSummary with_options = prvsly::SummaryOf(options);
  Check(with_options.source_port == kBootpClient && with_options.destination_port == kBootpServer, name,
        "the ports follow a header with options");

  std::vector<std::uint8_t> no_ports = BootpFrame();
  no_ports.resize(kPortsAt + 3);
  const prvsly::FrameSummary short_ports = prvsly::SummaryOf(no_ports);
  Check(short_ports.has_ip_header && !short_ports.has_ports, name, "a UDP header cut before its ports has none");
  std::vector<std::uint8_t> short_ip = BootpFrame();
  short_ip.resize(kIpAt + 19);
  Check(!prvsly::SummaryOf(short_ip).has_ip_header, name, "an IPv4 header cut short is none");
  Check(Words(short_ip) == "broadcast, IPv4, its header cut short", name, "and the log says so");
  std::vector<std::uint8_t> broken = BootpFrame();
  broken.at(kIpAt) = 0x44;  // 16 bytes of header, less than any
  Check(!prvsly::SummaryOf(broken).has_ip_header, name, "a header shorter than 20 bytes is none");
  std::vector<std::uint8_t> runt = BootpFrame();
  runt.resize(13);
  const prvsly::FrameSummary runt_summary = prvsly::SummaryOf(runt);
  Check(!runt_summary.has_header && runt_summary.ether_type == 0 &&
            runt_summary.destination == prvsly::FrameDestination::kUnicast,
        name, "a frame shorter than its Ethernet header has nothing");
  Check(Words(runt) == "shorter than its header", name, "and the log says so");
}

void TestRecord() {
  const char *name = "RPC record";
  std::vector<std::uint8_t> part{0x80, 0, 0};
  Check(!prvsly::JoinRecord(part).has_value(), name, "nothing until the mark is there");
  std::vector<std::uint8_t> cut{0x80, 0, 0, 4, 1, 2};
  Check(!prvsly::JoinRecord(cut).has_value(), name, "nor until its fragment is");
  std::vector<std::uint8_t> one{0x80, 0, 0, 2, 7, 8, 9};
  const std::optional<prvsly::JoinedRecord> single = prvsly::JoinRecord(one);
  Check(single && single->received == 6U && single->joined == 6U && one.at(4) == 7 && one.at(6) == 9, name,
        "one fragment, the last, is the record as it came, and what follows it stays");
  std::vector<std::uint8_t> two{0, 0, 0, 2, 1, 2, 0x80, 0, 0, 3, 3, 4, 5};
  Check(!prvsly::JoinRecord(std::span{two}.first(9)).has_value(), name, "a fragment that isn't the last waits for the rest");
  Check(two.at(4) == 1 && two.at(6) == 0x80, name, "and nothing is moved while it waits");
  const std::optional<prvsly::JoinedRecord> joined = prvsly::JoinRecord(two);
  const std::array<std::uint8_t, 9> expected{0x80, 0, 0, 5, 1, 2, 3, 4, 5};
  Check(joined && joined->received == 13U && joined->joined == 9U && std::equal(expected.begin(), expected.end(), two.begin()), name,
        "two fragments joined behind one mark that says their whole length, the inner mark gone");
}

}  // namespace

int main() {
  TestRipFamily();
  TestChecksumSum();
  TestFrameSummary();
  TestRecord();
  return prvsly::test::Finish();
}
