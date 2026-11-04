/**
 * @file web_address_test.cpp
 * @brief Tests the web UI's address as the screen shows it (`web_address.hpp`): HTTP's own port left out, any other one named, and a buffer too small.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/network/web_address.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace {

using prvsly::WebAddress;
using prvsly::test::Check;

constexpr const char *kName = "web address";
/// The address the tests name: `"10.0.0.159"`, the mockup's.
constexpr std::string_view kHost = "10.0.0.159";
/// The admin's second port: `8080`, which it takes where HTTP's own cannot be listened on.
constexpr std::uint16_t kFallbackPort = 8080;
/// Room for every address the tests write: `48` bytes, as the front end gives.
constexpr std::size_t kBufferBytes = 48;
/// Too little room for `"http://10.0.0.159/"`: `10` bytes.
constexpr std::size_t kSmallBytes = 10;

void TestPorts() {
  std::array<char, kBufferBytes> out{};
  Check(WebAddress(kHost, prvsly::kHttpPort, out) == "http://10.0.0.159/", kName, "HTTP's own port 80 is left out, as a browser takes it");
  Check(WebAddress(kHost, kFallbackPort, out) == "http://10.0.0.159:8080/", kName, "the fallback port 8080 is named, so the address opens the admin there");
  Check(WebAddress("previously.local", prvsly::kHttpPort, out) == "http://previously.local/", kName, "a name stands as an address does");
}

void TestRoom() {
  std::array<char, kSmallBytes> small{};
  Check(WebAddress(kHost, prvsly::kHttpPort, small).empty(), kName, "an address that does not fit gives nothing, never a part of one");
}

}  // namespace

int main() {
  TestPorts();
  TestRoom();
  return prvsly::test::Finish();
}
