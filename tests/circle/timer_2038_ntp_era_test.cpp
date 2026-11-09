//
// timer_2038_ntp_era_test.cpp
//
// Tests Circle's real timer.cpp and ntpclient.cpp in the pinned integration.
// CTimer must keep Unix time valid
// after the signed 32-bit boundary, including time zones on both sides of
// UTC. The NTP client must map era 0 and era 1 to Unix seconds, including
// the exact rollover second, refuse a reply whose Transmit Timestamp is 0 in
// all eight bytes (RFC 4330 section 5), and refuse a reply too short to hold
// that timestamp.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/interrupt.h>
#include <circle/net/ntpclient.h>
#include <circle/net/socket.h>
#include <circle/timer.h>

#include <cstdio>
#include <cstdlib>

#include "core/testing/check.hpp"

namespace circle_clock_test {
unsigned ntp_seconds = 0;
unsigned ntp_fraction = 0;
unsigned ntp_length = kNtpPacketSize;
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
}

void TestWestOfUtc() {
  CTimer &timer = Timer();
  Check(timer.SetTimeZone(-60) != FALSE, kTimerName, "UTC minus one hour is accepted");
  Check(timer.SetTime(kAfter2038, FALSE) != FALSE, kTimerName, "2038 is set as UTC in the western zone");
  Check(timer.GetTime() == kAfter2038 - 3600U, kTimerName, "the western local time is one hour behind");
  CheckUtc(timer, kAfter2038, "the western zone converts local time back to UTC after 2038");
  Check(timer.SetTime(1000, FALSE) == FALSE, kTimerName, "a time before the western offset reaches 1970 is refused");
}

/// @brief Half a second as the fraction of an NTP timestamp, so a test timestamp is never 0 in all eight bytes.
constexpr unsigned kHalfSecond = 0x80000000U;

/// @brief Asks the real NTP client for the time, from a server whose reply the test sets.
/// @param wire_seconds The seconds of the reply's Transmit Timestamp.
/// @param fraction Its fraction of a second; `kHalfSecond` by default.
/// @param length The reply's bytes; a whole packet by default.
/// @return What `CNTPClient::GetTime()` returns: Unix seconds, or `0` for a refused reply.
unsigned ReadNtpTime(unsigned wire_seconds, unsigned fraction = kHalfSecond,
                     unsigned length = circle_clock_test::kNtpPacketSize) {
  circle_clock_test::ntp_seconds = wire_seconds;
  circle_clock_test::ntp_fraction = fraction;
  circle_clock_test::ntp_length = length;
  CNetSubSystem network;
  CNTPClient client(&network);
  CIPAddress server;
  return client.GetTime(server);
}

void TestNtp() {
  Check(ReadNtpTime(3976214400U) == 1767225600U, kNtpName, "a date in era 0 keeps its Unix seconds");
  Check(ReadNtpTime(0xFFFFFFFFU) == 2085978495U, kNtpName, "the last second of era 0 keeps its Unix seconds");
  Check(ReadNtpTime(0) == 2085978496U, kNtpName, "the exact rollover is the first second of era 1");
  Check(ReadNtpTime(1) == 2085978497U, kNtpName, "the second after the rollover stays in era 1");
  Check(ReadNtpTime(61505151U) == kBefore2038, kNtpName, "the second before the 2038 boundary converts");
  Check(ReadNtpTime(61505152U) == kAfter2038, kNtpName, "the first second after the 2038 boundary converts");
}

void TestNtpRefused() {
  Check(ReadNtpTime(0, 0) == 0, kNtpName, "a Transmit Timestamp of 0 in all eight bytes is refused");
  Check(ReadNtpTime(0, 1) == 2085978496U, kNtpName, "seconds of 0 with a fraction are the rollover, not a missing timestamp");
  Check(ReadNtpTime(3976214400U, kHalfSecond, 44) == 0, kNtpName, "a reply of 44 bytes lacks the fraction and is refused");
  Check(ReadNtpTime(3976214400U, kHalfSecond, 47) == 0, kNtpName, "a reply of 47 bytes is refused");
}

}  // namespace

void CInterruptSystem::ConnectIRQ([[maybe_unused]] unsigned irq, [[maybe_unused]] TIRQHandler *handler,
                                 [[maybe_unused]] void *param) {}

void CInterruptSystem::DisconnectIRQ([[maybe_unused]] unsigned irq) {}

extern "C" void DelayLoop([[maybe_unused]] unsigned count) {}

extern "C" void assertion_failed(const char *expression, const char *file, unsigned line) {
  std::fprintf(stderr, "assertion failed: %s (%s:%u)\n", expression, file, line);
  std::abort();
}

int main() {
  TestUtc();
  TestEastOfUtc();
  TestWestOfUtc();
  TestNtp();
  TestNtpRefused();
  return prvsly::test::Finish();
}
