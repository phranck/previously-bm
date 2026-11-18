/**
 * @file slirp_expiry_test.cpp
 * @brief Runs SLiRP's own poll (`slirp.c`, with the patches the build
 *        applies) and checks that a UDP socket closes `SO_EXPIRE` after it
 *        was last used, whatever the wall clock does and across the wrap of
 *        SLiRP's millisecond clock (`patches/previous/slirp_uptime.diff`).
 *
 * The test sets the time since the machine started and the wall clock apart
 * (`slirp_test_stubs.c`), so it fails where SLiRP takes its clock from the
 * wall clock, and where it compares an expiry without regard to the wrap.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"

#include <cstdint>

extern "C" {
/**
 * @brief Starts SLiRP with no sockets at the given time (`slirp_test_stubs.c`).
 * @param uptime_ms The time since the machine started, in whole seconds' milliseconds.
 * @param wall_ms The wall clock, in milliseconds since 1970.
 */
void prvsly_test_slirp_reset(std::uint64_t uptime_ms, std::int64_t wall_ms);
/**
 * @brief Sets both clocks and runs SLiRP's poll once, which closes what has
 *        expired by then (`slirp_test_stubs.c`).
 * @param uptime_ms The time since the machine started, in whole seconds' milliseconds.
 * @param wall_ms The wall clock, in milliseconds since 1970.
 */
void prvsly_test_slirp_tick(std::uint64_t uptime_ms, std::int64_t wall_ms);
/**
 * @brief Opens a UDP socket, which expires `SO_EXPIRE` after SLiRP's clock.
 * @return Its number, or `-1` if the test has no more.
 */
int prvsly_test_slirp_open_udp();
/**
 * @brief Whether a socket the test opened is still open.
 * @param index Its number.
 * @return `1` while it is, `0` once SLiRP closed it.
 */
int prvsly_test_slirp_udp_is_open(int index);
/**
 * @brief SLiRP's `SO_EXPIRE`.
 * @return Milliseconds, `240000`.
 */
unsigned prvsly_test_slirp_expiry_ms();
}

namespace {

using prvsly::test::Check;

/// The name the checks print.
constexpr const char *kName = "slirp expiry";
/// The milliseconds in a second: `1000`.
constexpr std::uint64_t kSecondMs = 1000;
/// The milliseconds in an hour: `3600000`.
constexpr std::uint64_t kHourMs = 3600 * kSecondMs;
/// The milliseconds in a day: `86400000`.
constexpr std::uint64_t kDayMs = 24 * kHourMs;
/// The milliseconds after which SLiRP's clock, an `unsigned int`, starts
/// from `0` again: 2^32, `4294967296`, 49.7 days.
constexpr std::uint64_t kCounterWrapMs = std::uint64_t{1} << 32U;
/// A time since the machine started, far from the counter's wrap: an hour.
constexpr std::uint64_t kUptimeMs = kHourMs;
/// The time since the start in the last whole second before the counter's
/// first wrap: `4294967000`, 296 ms before it.
constexpr std::uint64_t kLastSecondBeforeWrapMs = kCounterWrapMs / kSecondMs * kSecondMs;
/// A wall clock far from the counter's wrap: November 16, 2026, 02:28 UTC,
/// in milliseconds since 1970.
constexpr std::int64_t kWallMs = 1794796080000;
/// The wall clock as the counter of an unpatched SLiRP wraps next:
/// November 21, 2026, 21:25:29.728 UTC, 418 times 2^32 milliseconds since
/// 1970.
constexpr std::int64_t kWallWrapMs = std::int64_t{418} << 32U;
/// The time since start at which the Pi's NTP sets its clock, which counted
/// from 1970 at start until then: 21 seconds.
constexpr std::uint64_t kNtpUptimeMs = 21 * kSecondMs;
/// How long before the counter's wrap a socket is made whose expiry lies
/// past the wrap: 100 seconds.
constexpr std::uint64_t kMadeBeforeWrapMs = 100 * kSecondMs;
/// How long after it was made the test looks at that socket first: 10
/// seconds, still before the wrap.
constexpr std::uint64_t kFirstLookMs = 10 * kSecondMs;

/**
 * @brief The wall clock that gives an unpatched SLiRP's counter the same
 *        value as the time since start, so both reach the wrap together, the
 *        wall clock on November 21, 2026.
 * @param uptime_ms The time since the machine started, in milliseconds.
 * @return The wall clock, in milliseconds since 1970.
 */
std::int64_t WallAtWrap(std::uint64_t uptime_ms) {
  return kWallWrapMs - static_cast<std::int64_t>(kCounterWrapMs) + static_cast<std::int64_t>(uptime_ms);
}

/**
 * @brief SLiRP's `SO_EXPIRE`, as a time on the test's clocks.
 * @return Milliseconds, `240000`.
 */
std::uint64_t ExpiryMs() { return prvsly_test_slirp_expiry_ms(); }

/// With both clocks moving together, a socket lives `SO_EXPIRE` and not
/// longer.
void TestExpiresAfterItsTime() {
  prvsly_test_slirp_reset(kUptimeMs, kWallMs);
  const int socket = prvsly_test_slirp_open_udp();
  const std::uint64_t before = ExpiryMs() - kSecondMs;
  prvsly_test_slirp_tick(kUptimeMs + before, kWallMs + static_cast<std::int64_t>(before));
  Check(prvsly_test_slirp_udp_is_open(socket) == 1, kName, "a socket is open a second before it expires");
  prvsly_test_slirp_tick(kUptimeMs + ExpiryMs(), kWallMs + static_cast<std::int64_t>(ExpiryMs()));
  Check(prvsly_test_slirp_udp_is_open(socket) == 0, kName, "and closed once it has expired");
}

/// NTP setting the Pi's clock from 1970 to the real time closes no socket.
void TestClockSetAheadClosesNothing() {
  prvsly_test_slirp_reset(kNtpUptimeMs - kSecondMs, static_cast<std::int64_t>(kNtpUptimeMs - kSecondMs));
  const int socket = prvsly_test_slirp_open_udp();
  prvsly_test_slirp_tick(kNtpUptimeMs, kWallMs);
  Check(prvsly_test_slirp_udp_is_open(socket) == 1, kName, "a socket stays open when NTP sets the clock from 1970");
  const std::uint64_t expiry = kNtpUptimeMs - kSecondMs + ExpiryMs();
  prvsly_test_slirp_tick(expiry, kWallMs + static_cast<std::int64_t>(expiry - kNtpUptimeMs));
  Check(prvsly_test_slirp_udp_is_open(socket) == 0, kName, "and closes once it has expired after the clock was set");
}

/// Setting the clock back keeps no socket past its time.
void TestClockSetBackKeepsNothing() {
  prvsly_test_slirp_reset(kUptimeMs, kWallMs);
  const int socket = prvsly_test_slirp_open_udp();
  const std::int64_t set_back = kWallMs - static_cast<std::int64_t>(kDayMs);
  prvsly_test_slirp_tick(kUptimeMs + kSecondMs, set_back + static_cast<std::int64_t>(kSecondMs));
  Check(prvsly_test_slirp_udp_is_open(socket) == 1, kName, "a socket stays open when the clock is set back a day");
  prvsly_test_slirp_tick(kUptimeMs + ExpiryMs(), set_back + static_cast<std::int64_t>(ExpiryMs()));
  Check(prvsly_test_slirp_udp_is_open(socket) == 0, kName, "and still closes once it has expired");
}

/// A socket made in the last `SO_EXPIRE` before the counter wraps, whose
/// expiry lies past the wrap, lives its full time.
void TestSocketMadeBeforeTheWrap() {
  const std::uint64_t made = kLastSecondBeforeWrapMs - kMadeBeforeWrapMs;
  prvsly_test_slirp_reset(made, WallAtWrap(made));
  const int socket = prvsly_test_slirp_open_udp();
  prvsly_test_slirp_tick(made + kFirstLookMs, WallAtWrap(made + kFirstLookMs));
  Check(prvsly_test_slirp_udp_is_open(socket) == 1, kName, "a socket made 100 s before the wrap is open 10 s later");
  const std::uint64_t before = made + ExpiryMs() - kSecondMs;
  prvsly_test_slirp_tick(before, WallAtWrap(before));
  Check(prvsly_test_slirp_udp_is_open(socket) == 1, kName, "and past the wrap until a second before it expires");
  prvsly_test_slirp_tick(made + ExpiryMs(), WallAtWrap(made + ExpiryMs()));
  Check(prvsly_test_slirp_udp_is_open(socket) == 0, kName, "and closed once it has expired");
}

/// A socket whose expiry falls between SLiRP's last poll before the wrap and
/// its first after closes at that first poll, and is not kept for 49.7 days.
void TestSocketDueAtTheWrap() {
  const std::uint64_t made = kLastSecondBeforeWrapMs - ExpiryMs();
  prvsly_test_slirp_reset(made, WallAtWrap(made));
  const int socket = prvsly_test_slirp_open_udp();
  const std::uint64_t last_before = kLastSecondBeforeWrapMs - kSecondMs;
  prvsly_test_slirp_tick(last_before, WallAtWrap(last_before));
  Check(prvsly_test_slirp_udp_is_open(socket) == 1, kName, "a socket due 296 ms before the wrap is open at the poll a second earlier");
  const std::uint64_t first_after = kLastSecondBeforeWrapMs + kSecondMs;
  prvsly_test_slirp_tick(first_after, WallAtWrap(first_after));
  Check(prvsly_test_slirp_udp_is_open(socket) == 0, kName, "and closed at the first poll after the wrap");
}

}  // namespace

int main() {
  TestExpiresAfterItsTime();
  TestClockSetAheadClosesNothing();
  TestClockSetBackKeepsNothing();
  TestSocketMadeBeforeTheWrap();
  TestSocketDueAtTheWrap();
  return prvsly::test::Finish();
}
