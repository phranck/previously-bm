//
// timer_2038_ntp_era_test.cpp
//
// Tests Circle's real timer.cpp and ntpclient.cpp in the pinned integration.
// CTimer must keep Unix time valid after the signed 32-bit boundary and up
// to 2106, including time zones on both sides of UTC, and refuse a time
// whose local time would leave that range. The NTP client must map era 0
// and era 1 to Unix seconds, including the exact rollover second, refuse a
// reply whose Transmit Timestamp is 0 in all eight bytes (RFC 4330 section
// 5), refuse a reply too short to hold that timestamp, refuse a packet of
// version 0 or not in the server's mode (RFC 4330 section 5 with erratum
// 2263), refuse a kiss-o'-death reply and a server that is not
// synchronized, by its leap indicator 3 or a stratum of 0 or from 16 (RFC
// 5905 appendix A.5.5.3), and log each refusal with the server.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/interrupt.h>
#include <circle/logger.h>
#include <circle/net/ntpclient.h>
#include <circle/net/socket.h>
#include <circle/timer.h>

#include <array>
#include <cstring>

#include "core/testing/check.hpp"

namespace circle_clock_test {
/// The leap indicator of a synchronized server without a leap second ahead: `0`.
constexpr unsigned kLeapNoWarning = 0;
/// The stratum of a server synchronized through one other server: `2`.
constexpr unsigned kStratumSecondary = 2;
/// The version a server answers with: `4`.
constexpr unsigned kNtpVersion = 4;
/// The mode of a server's reply to a client: `4`.
constexpr unsigned kNtpModeServer = 4;

unsigned ntp_seconds = 0;
unsigned ntp_fraction = 0;
unsigned ntp_length = kNtpPacketSize;
unsigned ntp_leap = kLeapNoWarning;
unsigned ntp_stratum = kStratumSecondary;
unsigned ntp_version = kNtpVersion;
unsigned ntp_mode = kNtpModeServer;
std::array<u8, kReferenceBytes> ntp_reference{};
}

namespace {

using prvsly::test::Check;

constexpr const char *kTimerName = "Circle timer after 2038";
constexpr const char *kNtpName = "Circle NTP era conversion";
constexpr unsigned kBefore2038 = 2147483647U;
constexpr unsigned kAfter2038 = 2147483648U;

void CheckUtc(CTimer &timer, unsigned expected, const char *what) {
  unsigned seconds = 0;
  unsigned micro_seconds = 0;
  const boolean read = timer.GetUniversalTime(&seconds, &micro_seconds);
  Check(read != FALSE && seconds == expected && timer.GetUniversalTime() == expected, kTimerName, what);
}

CTimer &Timer() {
  static CTimer *timer = new CTimer(nullptr);
  return *timer;
}

void TestUtc() {
  CTimer &timer = Timer();
  Check(timer.SetTimeZone(0) != FALSE, kTimerName, "UTC is accepted");
  Check(timer.SetTime(kBefore2038, FALSE) != FALSE, kTimerName, "the second before the boundary is set");
  CheckUtc(timer, kBefore2038, "the second before the boundary reads back");
  Check(timer.SetTime(kAfter2038, FALSE) != FALSE, kTimerName, "the first second after the boundary is set");
  CheckUtc(timer, kAfter2038, "the first second after the boundary reads back");
  Check(timer.SetTime(0xFFFFFFFFU, FALSE) != FALSE, kTimerName, "the largest unsigned Unix time is set");
  CheckUtc(timer, 0xFFFFFFFFU, "the largest unsigned Unix time reads back");
}

void TestEastOfUtc() {
  CTimer &timer = Timer();
  Check(timer.SetTimeZone(60) != FALSE, kTimerName, "UTC plus one hour is accepted");
  Check(timer.SetTime(kAfter2038, FALSE) != FALSE, kTimerName, "2038 is set as UTC in the eastern zone");
  Check(timer.GetTime() == kAfter2038 + 3600U, kTimerName, "the eastern local time is one hour ahead");
  CheckUtc(timer, kAfter2038, "the eastern zone converts local time back to UTC after 2038");
  Check(timer.SetTime(1000, FALSE) != FALSE, kTimerName, "a small UTC value is valid in the eastern zone");
  Check(timer.SetTime(1000, TRUE) != FALSE, kTimerName, "a small local time is accepted in the eastern zone");
  unsigned seconds = 0;
  unsigned micro_seconds = 0;
  Check(timer.GetUniversalTime(&seconds, &micro_seconds) == FALSE && timer.GetUniversalTime() == 0, kTimerName,
        "a local time before the eastern offset has no valid UTC value");
  Check(timer.SetTime(0xFFFFFFFFU - 3600U, FALSE) != FALSE, kTimerName,
        "the last UTC time whose eastern local time fits is set");
  CheckUtc(timer, 0xFFFFFFFFU - 3600U, "the last UTC time whose eastern local time fits reads back");
  Check(timer.SetTime(0xFFFFFFFFU - 3599U, FALSE) == FALSE, kTimerName,
        "a UTC time whose eastern local time would pass 2106 is refused");
  CheckUtc(timer, 0xFFFFFFFFU - 3600U, "a refused UTC time leaves the clock as it was");
}

void TestWestOfUtc() {
  CTimer &timer = Timer();
  Check(timer.SetTimeZone(-60) != FALSE, kTimerName, "UTC minus one hour is accepted");
  Check(timer.SetTime(kAfter2038, FALSE) != FALSE, kTimerName, "2038 is set as UTC in the western zone");
  Check(timer.GetTime() == kAfter2038 - 3600U, kTimerName, "the western local time is one hour behind");
  CheckUtc(timer, kAfter2038, "the western zone converts local time back to UTC after 2038");
  Check(timer.SetTime(1000, FALSE) == FALSE, kTimerName, "a time before the western offset reaches 1970 is refused");
  Check(timer.SetTime(3600, FALSE) != FALSE, kTimerName, "the first UTC time whose western local time is 1970 is set");
  CheckUtc(timer, 3600, "the first UTC time whose western local time is 1970 reads back");
}

/// @brief Half a second as the fraction of an NTP timestamp, so a test timestamp is never 0 in all eight bytes.
constexpr unsigned kHalfSecond = 0x80000000U;

/// @brief 2026-01-01 00:00:00 UTC in NTP seconds of era 0: `3976214400`.
constexpr unsigned kEra0Date = 3976214400U;
/// @brief `kEra0Date` in Unix seconds: `1767225600`.
constexpr unsigned kEra0DateUnix = 1767225600U;
/// @brief 1000 NTP seconds, 1900-01-01 00:16:40 UTC, a time an unsynchronized server's clock can show; it maps to 2036 in era 1.
constexpr unsigned kBefore1970 = 1000U;
/// @brief The leap indicator of a server announcing a leap second that adds one to the last minute of the day: `1`.
constexpr unsigned kLeapInsertSecond = 1;
/// @brief The leap indicator of a server announcing a leap second that takes one from the last minute of the day: `2`.
constexpr unsigned kLeapDeleteSecond = 2;
/// @brief The leap indicator of a server whose clock has never been synchronized: `3`.
constexpr unsigned kLeapNotSynchronized = 3;
/// @brief Stratum `0` on the wire: unspecified, which a server sends while unsynchronized and in a kiss-o'-death reply.
constexpr unsigned kStratumUnspecified = 0;
/// @brief The stratum of a primary server, synchronized to a reference clock: `1`.
constexpr unsigned kStratumPrimary = 1;
/// @brief The highest stratum of a synchronized server: `15`.
constexpr unsigned kStratumLastSecondary = 15;
/// @brief The stratum of an unsynchronized server, `MAXSTRAT` in RFC 5905: `16`.
constexpr unsigned kStratumUnsynchronized = 16;
/// @brief The highest value of the stratum's byte: `255`, a reserved stratum.
constexpr unsigned kStratumReservedLast = 255;
/// @brief Version `0`, which no NTP packet has.
constexpr unsigned kVersionNone = 0;
/// @brief The mode of a client's request: `3`, as in the request `CNTPClient` sends.
constexpr unsigned kModeClient = 3;
/// @brief The mode of a server's broadcast: `5`, which answers no request.
constexpr unsigned kModeBroadcast = 5;
/// @brief The Reference Identifier `RATE`, the kiss code of a server that asks its client to send less often.
constexpr std::array<u8, circle_clock_test::kReferenceBytes> kKissRate{'R', 'A', 'T', 'E'};
/// @brief A Reference Identifier with bytes outside printable ASCII at its first and third place.
constexpr std::array<u8, circle_clock_test::kReferenceBytes> kKissUnprintable{0x00, 'A', 0x7F, 'B'};
/// @brief The server's address, `192.0.2.123`, from the range RFC 5737 keeps for documentation.
constexpr std::array<u8, IP_ADDRESS_SIZE> kServerAddress{192, 0, 2, 123};

/// @brief A server's reply, as the test sets it. Each field's default is a synchronized server's whole reply.
struct NtpReply {
  unsigned seconds = 0;                                  ///< The seconds of the Transmit Timestamp; `0`, the NTP epoch, by default.
  unsigned fraction = kHalfSecond;                       ///< Its fraction of a second; `kHalfSecond` by default.
  unsigned length = circle_clock_test::kNtpPacketSize;   ///< The reply's bytes; a whole packet, `kNtpPacketSize`, by default.
  unsigned leap = circle_clock_test::kLeapNoWarning;     ///< The leap indicator, `0` to `3`; `kLeapNoWarning` by default.
  unsigned stratum = circle_clock_test::kStratumSecondary;  ///< The stratum, `0` to `255`; `kStratumSecondary` by default.
  unsigned version = circle_clock_test::kNtpVersion;     ///< The version, `0` to `7`; `kNtpVersion`, `4`, by default.
  unsigned mode = circle_clock_test::kNtpModeServer;     ///< The mode, `0` to `7`; `kNtpModeServer`, `4`, by default.
  std::array<u8, circle_clock_test::kReferenceBytes> reference{};  ///< The Reference Identifier; all `0` by default.
};

/// @brief Asks the real NTP client for the time, from a server at `kServerAddress` whose reply the test sets.
/// @param reply The server's reply.
/// @return What `CNTPClient::GetTime()` returns: Unix seconds, or `0` for a refused reply.
unsigned ReadNtpTime(const NtpReply &reply) {
  circle_clock_test::ntp_seconds = reply.seconds;
  circle_clock_test::ntp_fraction = reply.fraction;
  circle_clock_test::ntp_length = reply.length;
  circle_clock_test::ntp_leap = reply.leap;
  circle_clock_test::ntp_stratum = reply.stratum;
  circle_clock_test::ntp_version = reply.version;
  circle_clock_test::ntp_mode = reply.mode;
  circle_clock_test::ntp_reference = reply.reference;
  circle_clock_test::last_log[0] = '\0';
  CNetSubSystem network;
  CNTPClient client(&network);
  CIPAddress server(kServerAddress.data());
  return client.GetTime(server);
}

/// @brief Whether the last message Circle logged is the one expected.
/// @param expected The message, formatted.
/// @return `true` if `circle_clock_test::last_log` holds it.
bool Logged(const char *expected) { return std::strcmp(circle_clock_test::last_log, expected) == 0; }

void TestNtp() {
  Check(ReadNtpTime({.seconds = kEra0Date}) == kEra0DateUnix, kNtpName, "a date in era 0 keeps its Unix seconds");
  Check(ReadNtpTime({.seconds = 0xFFFFFFFFU}) == 2085978495U, kNtpName, "the last second of era 0 keeps its Unix seconds");
  Check(ReadNtpTime({.seconds = 0}) == 2085978496U, kNtpName, "the exact rollover is the first second of era 1");
  Check(ReadNtpTime({.seconds = 1}) == 2085978497U, kNtpName, "the second after the rollover stays in era 1");
  Check(ReadNtpTime({.seconds = 61505151U}) == kBefore2038, kNtpName, "the second before the 2038 boundary converts");
  Check(ReadNtpTime({.seconds = 61505152U}) == kAfter2038, kNtpName, "the first second after the 2038 boundary converts");
}

void TestNtpRefused() {
  Check(ReadNtpTime({.seconds = 0, .fraction = 0}) == 0, kNtpName, "a Transmit Timestamp of 0 in all eight bytes is refused");
  Check(ReadNtpTime({.seconds = 0, .fraction = 1}) == 2085978496U, kNtpName,
        "seconds of 0 with a fraction are the rollover, not a missing timestamp");
  Check(ReadNtpTime({.seconds = kEra0Date, .length = 44}) == 0, kNtpName, "a reply of 44 bytes lacks the fraction and is refused");
  Check(ReadNtpTime({.seconds = kEra0Date, .length = 47}) == 0, kNtpName, "a reply of 47 bytes is refused");
  Check(ReadNtpTime({.seconds = kEra0Date, .fraction = 0}) == kEra0DateUnix, kNtpName,
        "whole seconds without a fraction are a time");
}

void TestNtpNoServerReply() {
  Check(ReadNtpTime({.seconds = kEra0Date, .version = kVersionNone}) == 0, kNtpName, "a reply of version 0 is refused");
  Check(Logged("No server reply from 192.0.2.123 (version 0, mode 4)"), kNtpName,
        "a reply of version 0 is logged with the server, the version and the mode");
  Check(ReadNtpTime({.seconds = kEra0Date, .mode = kModeClient}) == 0, kNtpName,
        "a packet in a client's mode, such as the request itself, is refused");
  Check(Logged("No server reply from 192.0.2.123 (version 4, mode 3)"), kNtpName,
        "a packet in a client's mode is logged with the server, the version and the mode");
  Check(ReadNtpTime({.seconds = kEra0Date, .mode = kModeBroadcast}) == 0, kNtpName,
        "a broadcast packet, which answers no request, is refused");
}

void TestNtpKissOfDeath() {
  Check(ReadNtpTime({.seconds = kEra0Date, .stratum = kStratumUnspecified, .reference = kKissRate}) == 0, kNtpName,
        "a kiss-o'-death reply is refused");
  Check(Logged("Kiss code RATE from 192.0.2.123"), kNtpName, "a kiss-o'-death reply is logged with its kiss code and the server");
  Check(ReadNtpTime({.seconds = kEra0Date, .stratum = kStratumUnspecified, .reference = kKissUnprintable}) == 0,
        kNtpName, "a reply of stratum 0 with an unprintable reference is refused");
  Check(Logged("Kiss code ?A?B from 192.0.2.123"), kNtpName, "bytes of a kiss code outside printable ASCII are logged as ?");
}

void TestNtpUnsynchronized() {
  Check(ReadNtpTime({.seconds = kEra0Date, .leap = kLeapNotSynchronized}) == 0, kNtpName,
        "a server that has never been synchronized, leap indicator 3, is refused");
  Check(Logged("192.0.2.123 is not synchronized (leap indicator 3, stratum 2)"), kNtpName,
        "an unsynchronized server is logged with its leap indicator and its stratum");
  Check(ReadNtpTime({.seconds = kBefore1970, .leap = kLeapNotSynchronized}) == 0, kNtpName,
        "an unsynchronized server's time before 1970 does not become a time after 2036");
  Check(ReadNtpTime({.seconds = kEra0Date, .stratum = kStratumUnspecified}) == 0, kNtpName,
        "stratum 0, an unsynchronized server or a kiss-o'-death reply, is refused");
  Check(ReadNtpTime({.seconds = kEra0Date, .stratum = kStratumUnsynchronized}) == 0, kNtpName,
        "stratum 16, an unsynchronized server, is refused");
  Check(ReadNtpTime({.seconds = kEra0Date, .stratum = kStratumReservedLast}) == 0, kNtpName, "a reserved stratum is refused");
  Check(ReadNtpTime({.seconds = kEra0Date, .stratum = kStratumPrimary}) == kEra0DateUnix, kNtpName,
        "a primary server's time is used");
  Check(ReadNtpTime({.seconds = kEra0Date, .stratum = kStratumLastSecondary}) == kEra0DateUnix, kNtpName,
        "a server at stratum 15 is synchronized and its time is used");
  Check(ReadNtpTime({.seconds = kEra0Date, .leap = kLeapInsertSecond}) == kEra0DateUnix, kNtpName,
        "a server announcing an inserted leap second is synchronized and its time is used");
  Check(ReadNtpTime({.seconds = kEra0Date, .leap = kLeapDeleteSecond}) == kEra0DateUnix, kNtpName,
        "a server announcing a deleted leap second is synchronized and its time is used");
}

}  // namespace

void CInterruptSystem::ConnectIRQ([[maybe_unused]] unsigned irq, [[maybe_unused]] TIRQHandler *handler,
                                 [[maybe_unused]] void *param) {}

void CInterruptSystem::DisconnectIRQ([[maybe_unused]] unsigned irq) {}

extern "C" void DelayLoop([[maybe_unused]] unsigned count) {}

int main() {
  TestUtc();
  TestEastOfUtc();
  TestWestOfUtc();
  TestNtp();
  TestNtpRefused();
  TestNtpNoServerReply();
  TestNtpKissOfDeath();
  TestNtpUnsynchronized();
  return prvsly::test::Finish();
}
