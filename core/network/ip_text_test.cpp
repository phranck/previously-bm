/**
 * @file ip_text_test.cpp
 * @brief Tests which texts are an IPv4 or an IPv6 address (`ip_text.hpp`): the forms of each, and what is close to one but is not.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/network/ip_text.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace {

using prvsly::IsIpv4Text;
using prvsly::IsIpv6Text;
using prvsly::test::Check;

constexpr const char *kName = "ip text";
constexpr std::size_t kBufferBytes = 32;  ///< Room for the longest address written out.

void TestIpv4() {
  Check(IsIpv4Text("192.168.1.20") && IsIpv4Text("0.0.0.0") && IsIpv4Text("255.255.255.255") && IsIpv4Text("127.0.0.1"), kName,
        "dotted decimal with four numbers from 0 to 255");
  Check(!IsIpv4Text("256.1.1.1") && !IsIpv4Text("1.1.1.256") && !IsIpv4Text("1.1.1.1000"), kName, "a number above 255");
  Check(!IsIpv4Text("1.2.3") && !IsIpv4Text("1.2.3.4.5") && !IsIpv4Text("1.2.3."), kName, "not four numbers");
  Check(!IsIpv4Text("01.2.3.4") && !IsIpv4Text("1.2.3.04") && !IsIpv4Text("1.2.3.00"), kName, "a number with a leading zero");
  Check(!IsIpv4Text("1.2.3.-4") && !IsIpv4Text("1.2.3.+4") && !IsIpv4Text("1.2.3. 4") && !IsIpv4Text("1.2.3.0x4"), kName, "a sign, a blank or a prefix in a number");
  Check(!IsIpv4Text("") && !IsIpv4Text("...") && !IsIpv4Text("1..3.4") && !IsIpv4Text("localhost"), kName, "empty or no numbers");
  Check(!IsIpv4Text("1.2.3.4:80") && !IsIpv4Text("[1.2.3.4]"), kName, "a port or brackets are no part of the address");
}

void TestIpv6() {
  Check(IsIpv6Text("::1") && IsIpv6Text("::") && IsIpv6Text("fe80::2") && IsIpv6Text("1::") && IsIpv6Text("FE80::ABCD"), kName, "compressed forms in either case");
  Check(IsIpv6Text("1:2:3:4:5:6:7:8") && IsIpv6Text("0:0:0:0:0:0:0:1") && IsIpv6Text("2001:db8:0:0:0:0:2:1"), kName, "eight groups written out");
  Check(IsIpv6Text("1:2:3:4:5:6:7::") && IsIpv6Text("::2:3:4:5:6:7:8"), kName, "a :: that stands for one group");
  Check(IsIpv6Text("::ffff:192.168.1.20") && IsIpv6Text("1:2:3:4:5:6:1.2.3.4") && IsIpv6Text("::1.2.3.4"), kName, "an IPv4 address as the last two groups");
  Check(!IsIpv6Text("1:2:3:4:5:6:7") && !IsIpv6Text("1:2:3:4:5:6:7:8:9") && !IsIpv6Text("1:2:3:4:5:6:7:8::"), kName, "too few or too many groups");
  Check(!IsIpv6Text("1::2::3") && !IsIpv6Text(":::") && !IsIpv6Text("1:::2"), kName, "more than one ::");
  Check(!IsIpv6Text(":1") && !IsIpv6Text("1:") && !IsIpv6Text(":1::2") && !IsIpv6Text("1::2:"), kName, "a single colon at an end");
  Check(!IsIpv6Text("12345::1") && !IsIpv6Text("g::1") && !IsIpv6Text("1::-1") && !IsIpv6Text("1::+1") && !IsIpv6Text("1::0x1"), kName,
        "a group of five digits, a character that is no digit, a sign or a prefix");
  Check(!IsIpv6Text("1.2.3.4::1") && !IsIpv6Text("1:1.2.3.4:1::") && !IsIpv6Text("::1.2.3") && !IsIpv6Text("::1.2.3.256"), kName,
        "an IPv4 address anywhere but last, or a wrong one");
  Check(!IsIpv6Text("fe80::2%en0") && !IsIpv6Text("[::1]") && !IsIpv6Text("") && !IsIpv6Text("localhost") && !IsIpv6Text("1.2.3.4"), kName,
        "a zone, brackets, nothing, a name or an IPv4 address alone");
}

/** @brief The text AppendIpv4 writes. @param address The address. @return The text; empty if it did not fit. */
std::string Written(std::uint32_t address) {
  std::array<char, kBufferBytes> buffer{};
  prvsly::SpanWriter out(buffer);
  prvsly::AppendIpv4(out, address);
  return out.Failed() ? std::string{} : std::string(out.Written());
}

void TestWritingIpv4() {
  Check(Written(0xC0A80114) == "192.168.1.20" && Written(0) == "0.0.0.0" && Written(0xFFFFFFFF) == "255.255.255.255" && Written(0x0A000007) == "10.0.0.7", kName,
        "the first number is the top byte, and each is written in decimal");
  Check(IsIpv4Text(Written(0x7F000001)) && IsIpv4Text(Written(0x01020304)), kName, "what is written reads back as an address");
  std::array<char, 6> small{};
  prvsly::SpanWriter out(small);
  prvsly::AppendIpv4(out, 0xC0A80114);
  Check(out.Failed(), kName, "an address that does not fit fails the writer");
}

}  // namespace

int main() {
  TestWritingIpv4();
  TestIpv4();
  TestIpv6();
  return prvsly::test::Finish();
}
