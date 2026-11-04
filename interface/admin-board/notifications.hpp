/**
 * @file notifications.hpp
 * @brief What is worth telling whoever has the admin open, decided on the board.
 *
 * `GET /api/notifications` answers the notifications the readings of
 * `GET /api/pi` give rise to, so every browser draws what this decides: power
 * that is too weak now, a chip that is too hot, a card that is nearly full. It
 * answers names, a level and numbers, never sentences, because a sentence
 * written here could only ever be in one language; the page keeps its words
 * for each name as `notification.<name>.*`. The Python service's notifications
 * about new releases and a crashed emulator have nothing to stand on in the
 * kernel, so the kernel has none. Pure, so `notifications_test.cpp` tests it
 * on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_BOARD_NOTIFICATIONS_HPP_
#define PRVSLY_INTERFACE_ADMIN_BOARD_NOTIFICATIONS_HPP_

#include "interface/admin-board/pi_readings.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// The share of the card, in per cent, from which it is said to be full: `90`. The disk images and the shared folder both live on it, and above this an unpack can run out of room part way through.
inline constexpr std::uint32_t kDiskFullPercent = 90;

/// The most numbers one notification carries: `2`.
inline constexpr std::size_t kNotificationValuesMax = 2;

/// The most notifications the readings can give rise to at once: `3`, the power, the temperature and the card.
inline constexpr std::size_t kNotificationsMax = 3;

/// A number that fills in the words of a notification.
struct NotificationValue {
  std::string_view key;       ///< What the number is called in the page's words, such as `limit`; empty by default.
  std::int64_t value = 0;     ///< The number; `0` by default.
};

/// One thing worth saying.
struct Notification {
  std::string_view name;                                       ///< Which one it is: `power`, `temperature` or `disk`. The page keys its words by it; empty by default.
  std::array<NotificationValue, kNotificationValuesMax> values{};  ///< The numbers that fill its words; the first `value_count` are set.
  std::size_t value_count = 0;                                 ///< How many numbers it carries, from `0` to `kNotificationValuesMax`; `0` by default.
};

/**
 * @brief Which readings give rise to a notification.
 * @param readings What `ReadPi()` took.
 * @param out Where the notifications go, in the order power, temperature, card; room for `kNotificationsMax` holds them all.
 * @return How many were written. `power` when the supply is too weak now (what was too weak and is not now is the page's own to show), `temperature` from `kTemperatureLimitCelsius` up, `disk` from `kDiskFullPercent` of the card used. A reading that is missing gives none.
 */
[[nodiscard]] std::size_t WorthSaying(const PiReadings &readings, std::span<Notification> out);

/**
 * @brief Writes the answer: an object with the member `notifications`, a list of objects with `name`, `level`, `reading` and `values`.
 * @param body The writer; nothing is written to it yet.
 * @param notifications What `WorthSaying()` gave.
 *
 * Every notification is an alert, and none has a reading: it comes back for
 * somebody who closed it when the condition has gone and returned.
 */
void WriteNotifications(json::Writer &body, std::span<const Notification> notifications);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_BOARD_NOTIFICATIONS_HPP_
