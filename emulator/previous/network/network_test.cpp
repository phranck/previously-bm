//
// network_test.cpp
//
// Tests what the NeXT's network works out without SLiRP
// (emulator/previous/network/rip_family.hpp, rpc_record.hpp): a RIP packet
// from SLiRP gets RIP's family for IP and a checksum that is right, unless
// the C library's family is RIP's already, the packet is no RIP packet, it
// is too short, or it has no checksum; a checksum of 0 sent as 0xFFFF; the
// UDP checksum's sum over an odd length and with carries; and an RPC
// record's length, once its mark has arrived.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "emulator/previous/network/rip_family.hpp"
#include "emulator/previous/network/rpc_record.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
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
  TestRecord();
  return prvsly::test::Finish();
}
