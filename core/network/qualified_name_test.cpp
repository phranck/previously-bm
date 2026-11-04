/**
 * @file qualified_name_test.cpp
 * @brief Tests the hostname under a domain (`qualified_name.hpp`): the joined name, and the cases that leave the hostname as it is.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/network/qualified_name.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstddef>

namespace {

using prvsly::QualifiedName;
using prvsly::test::Check;

constexpr const char *kName = "qualified name";
constexpr std::size_t kRoomBytes = 64;       ///< Room for any name these tests join.
constexpr std::size_t kTooSmallBytes = 14;   ///< One byte less than `next5.fritz.box`, which is 15.

void TestJoined() {
  std::array<char, kRoomBytes> room{};
  Check(QualifiedName("next5", "fritz.box", room) == "next5.fritz.box", kName, "the hostname, a dot and the domain");
  Check(QualifiedName("next5", "fritz.box", room).data() == room.data(), kName, "the joined name is written into the buffer");
}

void TestNoDomain() {
  std::array<char, kRoomBytes> room{};
  const std::string_view name = "next5";
  Check(QualifiedName(name, "", room) == "next5" && QualifiedName(name, "", room).data() == name.data(), kName, "without a domain the hostname is the name");
}

void TestDoesNotFit() {
  std::array<char, kTooSmallBytes> small{};
  Check(QualifiedName("next5", "fritz.box", small) == "next5", kName, "a joined name that does not fit leaves the hostname as it is");
  std::array<char, kTooSmallBytes + 1> exact{};
  Check(QualifiedName("next5", "fritz.box", exact) == "next5.fritz.box", kName, "a joined name that fills the buffer exactly fits");
}

}  // namespace

int main() {
  TestJoined();
  TestNoDomain();
  TestDoesNotFit();
  return prvsly::test::Finish();
}
