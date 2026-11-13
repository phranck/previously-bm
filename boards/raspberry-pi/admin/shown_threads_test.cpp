/**
 * @file shown_threads_test.cpp
 * @brief Tests that the claim code and the port the Pi shows are read whole
 *        while another thread publishes them (`shown_claim_code.hpp`,
 *        `shown_port.hpp`), with a thread on the host as the admin's core and
 *        one as the emulator's.
 *
 * For each, the admin's thread publishes numbered values while the emulator's
 * reads the latest (`AcrossThreads()` in `core/testing/across_threads.hpp`).
 * Built with ThreadSanitizer, which reports any data race between the two.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/shown_claim_code.hpp"
#include "boards/raspberry-pi/admin/shown_port.hpp"

#include "core/testing/across_threads.hpp"
#include "core/testing/check.hpp"
#include "interface/admin-access/claim_code.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace {

using prvsly::test::AcrossThreads;
using prvsly::test::Check;
using prvsly::test::Found;
using prvsly::test::Look;

/// What the tests report as: `"shown threads"`.
constexpr const char *kName = "shown threads";
/// The codes the admin's thread publishes, numbered from `1`: `9999`, the most
/// a code's half holds (`kHalfDigits`).
constexpr std::uint64_t kCodes = 9999;
/// The digits of each half of a code, which both hold its number: `4`.
constexpr std::size_t kHalfDigits = prvsly::admin::kClaimCodeDigits / 2;
/// The base the digits count in: `10`.
constexpr std::uint64_t kDecimal = 10;
/// The ports the admin's thread publishes, numbered from `1`: `65535`, every
/// port there is.
constexpr std::uint64_t kPorts = 65535;

/**
 * @brief The code of a number, both of its halves that number.
 * @param number The number, from `1` to `kCodes`.
 * @return Its `kHalfDigits` decimal digits, with leading zeros, twice.
 */
std::string CodeOf(std::uint64_t number) {
  std::string half(kHalfDigits, '0');
  for (std::size_t index = kHalfDigits; index > 0 && number > 0; --index, number /= kDecimal) {
    half.at(index - 1) = static_cast<char>('0' + number % kDecimal);
  }
  return half + half;
}

/**
 * @brief The number of a code's first half.
 * @param code The code read.
 * @return The number its first `kHalfDigits` digits give.
 */
std::uint64_t NumberOf(std::string_view code) {
  std::uint64_t number = 0;
  for (const char digit : code.substr(0, kHalfDigits)) {
    number = number * kDecimal + static_cast<std::uint64_t>(digit - '0');
  }
  return number;
}

/** @brief Publishes claim codes on one thread and reads them on another, and checks every code read. */
void TestClaimCodeAcrossThreads() {
  const Found found = AcrossThreads(
      kCodes, [](std::uint64_t number) { prvsly::PublishClaimCode(CodeOf(number)); },
      []() -> std::optional<Look> {
        std::array<char, prvsly::admin::kClaimCodeDigits> digits{};
        const std::size_t length = prvsly::PublishedClaimCode(digits);
        if (length == 0) {
          return std::nullopt;
        }
        const std::string_view code{digits.data(), length};
        const std::uint64_t number = NumberOf(code);
        return Look{.number = number, .whole = code == CodeOf(number)};
      });
  std::array<char, prvsly::admin::kClaimCodeDigits> last{};
  const std::size_t length = prvsly::PublishedClaimCode(last);
  Check(found.every_one_whole && found.never_back && std::string_view{last.data(), length} == CodeOf(kCodes), kName,
        "every code read while another thread published is one publication's, none goes back, and the last is the latest");
}

/** @brief Publishes ports on one thread and reads them on another, and checks the ports read. */
void TestPortAcrossThreads() {
  const Found found = AcrossThreads(
      kPorts, [](std::uint64_t number) { prvsly::PublishAdminPort(static_cast<std::uint16_t>(number)); },
      []() -> std::optional<Look> {
        const std::uint16_t port = prvsly::PublishedAdminPort();
        if (port == prvsly::kNoAdminPort) {
          return std::nullopt;
        }
        return Look{.number = port};
      });
  Check(found.never_back && prvsly::PublishedAdminPort() == kPorts, kName,
        "no port read while another thread published goes back, and the last is the latest");
}

}  // namespace

/**
 * @brief Runs the tests across threads.
 * @return The check framework's result.
 */
int main() {
  TestClaimCodeAcrossThreads();
  TestPortAcrossThreads();
  return prvsly::test::Finish();
}
