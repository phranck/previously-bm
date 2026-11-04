/**
 * @file notifications.cpp
 * @brief What is worth saying: see `notifications.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-board/notifications.hpp"

#include "core/memory/span_at.hpp"

#include <algorithm>
#include <cmath>

namespace prvsly::admin {

namespace {

constexpr std::string_view kNamePower = "power";               ///< The notification about a supply that is too weak.
constexpr std::string_view kNameTemperature = "temperature";   ///< The notification about a chip that is too hot.
constexpr std::string_view kNameDisk = "disk";                 ///< The notification about a card that is nearly full.
constexpr std::string_view kKeyTemperature = "temperature";    ///< In the temperature's words: how hot the chip is, rounded.
constexpr std::string_view kKeyLimit = "limit";                ///< In the temperature's words: where it becomes a warning.
constexpr std::string_view kKeyPercent = "percent";            ///< In the card's words: how much is used.
constexpr std::string_view kKeyFreeMb = "free_mb";             ///< In the card's words: how much is free.
constexpr std::string_view kKeyNotifications = "notifications";  ///< The member that holds the list.
constexpr std::string_view kKeyName = "name";                  ///< In a notification: which one it is.
constexpr std::string_view kKeyLevel = "level";                ///< In a notification: how much it matters.
constexpr std::string_view kKeyReading = "reading";            ///< In a notification: what has to change for one that was closed to come back.
constexpr std::string_view kKeyValues = "values";              ///< In a notification: the numbers that fill its words.
constexpr std::string_view kLevelAlert = "alert";              ///< The level of every notification here: something to act on.

}  // namespace

std::size_t WorthSaying(const PiReadings &readings, std::span<Notification> out) {
  std::size_t count = 0;
  const auto say = [&out, &count](const Notification &notification) {
    if (count < out.size()) {
      At(out, count) = notification;
      ++count;
    }
  };
  if (readings.throttled && UnderVoltageNow(*readings.throttled)) {
    say({.name = kNamePower});
  }
  if (readings.temperature_celsius && *readings.temperature_celsius >= static_cast<double>(kTemperatureLimitCelsius)) {
    say({.name = kNameTemperature,
         .values = {{{.key = kKeyTemperature, .value = std::llround(*readings.temperature_celsius)}, {.key = kKeyLimit, .value = kTemperatureLimitCelsius}}},
         .value_count = kNotificationValuesMax});
  }
  if (readings.disk && UsedPercent(*readings.disk) >= kDiskFullPercent) {
    say({.name = kNameDisk,
         .values = {{{.key = kKeyPercent, .value = UsedPercent(*readings.disk)}, {.key = kKeyFreeMb, .value = readings.disk->free_mb}}},
         .value_count = kNotificationValuesMax});
  }
  return count;
}

void WriteNotifications(json::Writer &body, std::span<const Notification> notifications) {
  body.BeginObject();
  body.Key(kKeyNotifications);
  body.BeginArray();
  for (const Notification &notification : notifications) {
    body.BeginObject();
    body.Key(kKeyName);
    body.String(notification.name);
    body.Key(kKeyLevel);
    body.String(kLevelAlert);
    body.Key(kKeyReading);
    body.String({});
    body.Key(kKeyValues);
    body.BeginObject();
    for (const NotificationValue &value : std::span(notification.values).first(std::min(notification.value_count, notification.values.size()))) {
      body.Key(value.key);
      body.Integer(value.value);
    }
    body.EndObject();
    body.EndObject();
  }
  body.EndArray();
  body.EndObject();
}

}  // namespace prvsly::admin
