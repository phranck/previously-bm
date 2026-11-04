/**
 * @file notifications_test.cpp
 * @brief Tests what is worth saying (`notifications.hpp`): which readings give rise to a notification, in which order, and how the answer reads.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-board/notifications.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace {

using prvsly::admin::DiskReading;
using prvsly::admin::kDiskFullPercent;
using prvsly::admin::kNotificationsMax;
using prvsly::admin::kTemperatureLimitCelsius;
using prvsly::admin::Notification;
using prvsly::admin::PiReadings;
using prvsly::admin::WorthSaying;
using prvsly::json::Writer;
using prvsly::test::Check;

constexpr const char *kName = "notifications";
constexpr std::size_t kBufferBytes = 1024;
constexpr double kQuietTemperature = 52.1;
constexpr std::uint32_t kUnderVoltageNow = 0x1;
constexpr std::uint32_t kUnderVoltageBefore = 0x10000;
constexpr std::uint32_t kCardMb = 30000;

/** @brief A board with nothing to say about itself. @return Its readings. */
PiReadings Quiet() {
  return {.temperature_celsius = kQuietTemperature, .throttled = 0, .disk = DiskReading{.total_mb = kCardMb, .free_mb = kCardMb / 2}};
}

/** @brief A card with a share used. @param percent The share in per cent; the card is 1000 megabytes. @return Its reading. */
DiskReading CardUsed(std::uint32_t percent) {
  constexpr std::uint32_t kCard = 1000;
  return {.total_mb = kCard, .free_mb = kCard - kCard * percent / prvsly::admin::kPercentOfAll};
}

/** @brief Whatever readings give rise to. @param readings What was read. @param out Where it goes. @return The notifications. */
std::span<const Notification> Said(const PiReadings &readings, std::array<Notification, kNotificationsMax> &out) {
  return std::span<const Notification>(out).first(WorthSaying(readings, out));
}

/** @brief The names of the notifications, joined. @param said What was said. @return The names in order, each followed by a comma. */
std::string Names(std::span<const Notification> said) {
  std::string names;
  for (const Notification &notification : said) {
    names += std::string(notification.name) + ",";
  }
  return names;
}

void TestAQuietBoardSaysNothing() {
  std::array<Notification, kNotificationsMax> out{};
  Check(Said(Quiet(), out).empty(), kName, "a board with nothing to say about itself says nothing");
}

void TestUnderVoltageNowIsSaid() {
  std::array<Notification, kNotificationsMax> out{};
  PiReadings readings = Quiet();
  readings.throttled = kUnderVoltageNow;
  const std::span<const Notification> said = Said(readings, out);
  Check(said.size() == 1 && said[0].name == "power" && said[0].value_count == 0, kName, "power that is too weak now is said, with no numbers");
}

void TestUnderVoltageThatWasAndIsNotNowIsNotSaid() {
  std::array<Notification, kNotificationsMax> out{};
  PiReadings readings = Quiet();
  readings.throttled = kUnderVoltageBefore;
  Check(Said(readings, out).empty(), kName, "the moment a drive was plugged in is worth knowing in the window and not worth interrupting anybody for");
}

void TestTheTemperatureIsSaidFromTheLimit() {
  std::array<Notification, kNotificationsMax> out{};
  PiReadings readings = Quiet();
  readings.temperature_celsius = kTemperatureLimitCelsius - 0.1;
  Check(Said(readings, out).empty(), kName, "just under the limit says nothing");
  readings.temperature_celsius = static_cast<double>(kTemperatureLimitCelsius);
  const std::span<const Notification> at_limit = Said(readings, out);
  Check(at_limit.size() == 1 && at_limit[0].name == "temperature" && at_limit[0].value_count == 2 && at_limit[0].values[0].key == "temperature" &&
            at_limit[0].values[0].value == kTemperatureLimitCelsius && at_limit[0].values[1].key == "limit" && at_limit[0].values[1].value == kTemperatureLimitCelsius,
        kName, "at the limit it is said, with the temperature and the limit");
  readings.temperature_celsius = 83.6;
  Check(Said(readings, out)[0].values[0].value == 84, kName, "the temperature in its words is a whole number, rounded");
}

void TestACardThatIsNearlyFullIsSaid() {
  std::array<Notification, kNotificationsMax> out{};
  PiReadings readings = Quiet();
  readings.disk = CardUsed(kDiskFullPercent - 1);
  Check(Said(readings, out).empty(), kName, "a card one per cent below the limit says nothing");
  readings.disk = CardUsed(kDiskFullPercent);
  const std::span<const Notification> full = Said(readings, out);
  Check(full.size() == 1 && full[0].name == "disk" && full[0].values[0].key == "percent" && full[0].values[0].value == kDiskFullPercent && full[0].values[1].key == "free_mb" &&
            full[0].values[1].value == readings.disk->free_mb,
        kName, "at the limit it is said, with how much is used and how much is free");
}

void TestReadingsTheBoardCouldNotTakeSayNothing() {
  std::array<Notification, kNotificationsMax> out{};
  PiReadings blank;
  Check(Said(blank, out).empty(), kName, "a reading that is missing gives no notification");
}

void TestSeveralAreSaidInTheOrderPowerTemperatureCard() {
  std::array<Notification, kNotificationsMax> out{};
  PiReadings readings = Quiet();
  readings.throttled = kUnderVoltageNow;
  readings.temperature_celsius = 90.0;
  readings.disk = CardUsed(100);
  Check(Names(Said(readings, out)) == "power,temperature,disk,", kName, "the power comes first, then the heat, then the card");
}

void TestARoomTooSmallKeepsTheFirst() {
  std::array<Notification, 2> out{};
  PiReadings readings = Quiet();
  readings.throttled = kUnderVoltageNow;
  readings.temperature_celsius = 90.0;
  readings.disk = CardUsed(100);
  Check(WorthSaying(readings, out) == 2 && out[0].name == "power" && out[1].name == "temperature", kName, "a list with less room than there is to say keeps the first of them");
}

void TestTheAnswerIsAListOfAlerts() {
  std::array<Notification, kNotificationsMax> out{};
  PiReadings readings = Quiet();
  readings.throttled = kUnderVoltageNow;
  readings.disk = CardUsed(95);
  std::array<char, kBufferBytes> buffer{};
  Writer body(buffer);
  prvsly::admin::WriteNotifications(body, Said(readings, out));
  Check(!body.Failed() &&
            body.Written() == R"({"notifications":[{"name":"power","level":"alert","reading":"","values":{}},)"
                              R"({"name":"disk","level":"alert","reading":"","values":{"percent":95,"free_mb":50}}]})",
        kName, "every notification is an alert with the numbers that fill its words and no reading");
  std::array<char, kBufferBytes> empty_buffer{};
  Writer empty(empty_buffer);
  prvsly::admin::WriteNotifications(empty, {});
  Check(empty.Written() == R"({"notifications":[]})", kName, "nothing to say is an empty list");
}

}  // namespace

int main() {
  TestAQuietBoardSaysNothing();
  TestUnderVoltageNowIsSaid();
  TestUnderVoltageThatWasAndIsNotNowIsNotSaid();
  TestTheTemperatureIsSaidFromTheLimit();
  TestACardThatIsNearlyFullIsSaid();
  TestReadingsTheBoardCouldNotTakeSayNothing();
  TestSeveralAreSaidInTheOrderPowerTemperatureCard();
  TestARoomTooSmallKeepsTheFirst();
  TestTheAnswerIsAListOfAlerts();
  return prvsly::test::Finish();
}
