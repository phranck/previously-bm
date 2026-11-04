//
// dhcp_domain_name_test.cpp
//
// Tests of the domain name a DHCP server gives, read from the value of its
// option 15 (include/circle/net/dhcpdomainname.h, which
// patches/circle/dhcp_domain_name.diff adds to Circle): a name of labels
// joined by dots is kept as it is; NUL bytes at the end and one dot after the
// last label are dropped; and a value that is empty, too long, has an empty
// or too long label, a label that begins or ends with a hyphen, or any
// character but letters, digits, hyphens and dots is refused and leaves an
// empty text.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/net/dhcpdomainname.h>

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

#include "core/testing/check.hpp"

namespace {

using prvsly::test::Check;

constexpr const char *kName = "DHCP domain name";

constexpr char kFilled = 'x';  ///< What the output holds before a read, so a refused value is seen to clear it.

/// @brief The result of reading a value.
struct Read {
  bool accepted = false;  ///< Whether the value was a domain name; `false` by default.
  std::string text;       ///< What the output held afterwards; empty by default.
};

/// @brief Reads a value as option 15's.
/// @param value The value's bytes.
/// @return Whether it was taken, and the text in the output.
Read ReadValue(std::string_view value) {
  std::array<char, DHCP_DOMAIN_NAME_MAX + 1> out{};
  out.fill(kFilled);
  const bool accepted = DHCPReadDomainName(reinterpret_cast<const u8 *>(value.data()), static_cast<unsigned>(value.size()), out.data());
  return {.accepted = accepted, .text = std::string(out.data())};
}

/// @brief A name of labels.
/// @param labels How many labels.
/// @param label_length Each label's characters.
/// @return The labels joined by dots.
std::string Labels(std::size_t labels, std::size_t label_length) {
  std::string name;
  for (std::size_t label = 0; label < labels; label++) {
    name += (label == 0 ? "" : ".") + std::string(label_length, 'a');
  }
  return name;
}

void TestNames() {
  const Read box = ReadValue("fritz.box");
  Check(box.accepted && box.text == "fritz.box", kName, "a name of two labels is kept");
  const Read single = ReadValue("lan");
  Check(single.accepted && single.text == "lan", kName, "a name of one label is kept");
  const Read mixed = ReadValue("Home-1.Example.COM");
  Check(mixed.accepted && mixed.text == "Home-1.Example.COM", kName, "letters in either case, digits and inner hyphens are kept as they are");
}

void TestEnds() {
  const Read terminated = ReadValue(std::string_view("fritz.box\0\0", 11));
  Check(terminated.accepted && terminated.text == "fritz.box", kName, "NUL bytes at the end are not part of the name");
  const Read rooted = ReadValue("fritz.box.");
  Check(rooted.accepted && rooted.text == "fritz.box", kName, "the dot after the last label is not part of the name");
  const Read both = ReadValue(std::string_view("fritz.box.\0", 11));
  Check(both.accepted && both.text == "fritz.box", kName, "a NUL after the dot, both dropped");
}

void TestLimits() {
  Check(ReadValue(Labels(1, DHCP_DOMAIN_LABEL_MAX)).accepted && !ReadValue(Labels(1, DHCP_DOMAIN_LABEL_MAX + 1)).accepted, kName, "a label of 63 characters is the longest");
  const std::string longest = Labels(3, DHCP_DOMAIN_LABEL_MAX) + "." + std::string(DHCP_DOMAIN_NAME_MAX - (3 * (DHCP_DOMAIN_LABEL_MAX + 1)), 'b');
  Check(longest.size() == DHCP_DOMAIN_NAME_MAX && ReadValue(longest).accepted, kName, "a name of 253 characters is the longest");
  Check(!ReadValue(longest + "b").accepted, kName, "a name of 254 characters is too long");
}

void TestRefused() {
  const std::array<std::string_view, 12> refused{"", ".", "..", "a..b", ".fritz.box", "-fritz.box", "fritz-.box", "fritz.-box", "fritz.box-", "fritz box", "fr\xC3\xBCtz.box", "fritz_box.example"};
  for (const std::string_view value : refused) {
    const Read read = ReadValue(value);
    Check(!read.accepted && read.text.empty(), kName, ("refused with an empty text: " + std::string(value)).c_str());
  }
  const Read inside = ReadValue(std::string_view("fritz\0box", 9));
  Check(!inside.accepted && inside.text.empty(), kName, "a NUL inside the name");
  const Read nuls = ReadValue(std::string_view("\0\0", 2));
  Check(!nuls.accepted && nuls.text.empty(), kName, "NUL bytes alone are no name");
}

}  // namespace

int main() {
  TestNames();
  TestEnds();
  TestLimits();
  TestRefused();
  return prvsly::test::Finish();
}
