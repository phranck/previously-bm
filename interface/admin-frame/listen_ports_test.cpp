/**
 * @file listen_ports_test.cpp
 * @brief Tests the choice of the port the admin listens on (`listen_ports.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/listen_ports.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace {

using prvsly::admin::ListenOnFirst;
using prvsly::test::Check;

constexpr const char *kName = "listen ports";
/// The port tried first, as the Pi's admin tries HTTP's own port.
constexpr std::uint16_t kFirst = 80;
/// The port tried after it, as the Pi's admin tries its fallback.
constexpr std::uint16_t kSecond = 8080;
/// The two in the order they are tried.
constexpr std::array<std::uint16_t, 2> kPorts = {kFirst, kSecond};

/** @brief A listener that refuses the ports it is told are taken, and keeps the ports it was asked for. */
struct Ports {
  std::vector<std::uint16_t> taken;  ///< The ports another server holds; none by default.
  std::vector<std::uint16_t> asked;  ///< The ports asked for, in order; none at the start.

  /**
   * @brief Listens on a port, as `PiAdmin::Listen()` does.
   * @param port The port, any.
   * @return `false` for a port in `taken`, `true` for any other.
   */
  bool Listen(std::uint16_t port) {
    asked.push_back(port);
    for (const std::uint16_t held : taken) {
      if (held == port) {
        return false;
      }
    }
    return true;
  }
};

/**
 * @brief The port chosen with the given ports taken.
 * @param ports The listener, with its taken ports; it keeps the ports asked for.
 * @return What `ListenOnFirst()` gives.
 */
std::optional<std::uint16_t> Chosen(Ports &ports) {
  return ListenOnFirst(kPorts, [&ports](std::uint16_t port) { return ports.Listen(port); });
}

void TestTheFirstFreePortIsTaken() {
  Ports free{};
  Check(Chosen(free) == kFirst && free.asked == std::vector<std::uint16_t>{kFirst}, kName, "a free first port is the one, and no other is asked for");
  Ports first_taken{.taken = {kFirst}, .asked = {}};
  Check(Chosen(first_taken) == kSecond && first_taken.asked == std::vector<std::uint16_t>{kFirst, kSecond}, kName,
        "with the first taken, the second is the one, asked for after the first");
}

void TestNoFreePortGivesNone() {
  Ports both_taken{.taken = {kFirst, kSecond}, .asked = {}};
  Check(!Chosen(both_taken).has_value() && both_taken.asked.size() == kPorts.size(), kName, "with every port taken there is none, after each was asked for");
  Ports none{};
  Check(!ListenOnFirst(std::span<const std::uint16_t>{}, [&none](std::uint16_t port) { return none.Listen(port); }).has_value() && none.asked.empty(),
        kName, "no ports to try give none");
}

}  // namespace

int main() {
  TestTheFirstFreePortIsTaken();
  TestNoFreePortGivesNone();
  return prvsly::test::Finish();
}
