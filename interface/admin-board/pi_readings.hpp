/**
 * @file pi_readings.hpp
 * @brief What `GET /api/pi` tells about the board underneath: its model, temperature, power, supply voltage, emulator, sound output, memory and card.
 *
 * The answer has the fields of the Python service's, so the page reads it
 * unchanged. A reading the board cannot take is `null`. `crashes` is `null`
 * always, since it needs a record of an emulator that ended badly and the
 * kernel halts on a crash. `supply_v` is the supply voltage a Pi 5 measures,
 * in volts with `kSupplyPlaces` places, and `null` on a board that cannot
 * measure it, such as the Pi 4. `sound` is the state the kernel keeps of the
 * output playing (`core/sound/sound_state.hpp`), as
 * `{"output":"hdmi","name":"HDMI0"}`: `output` is `usb`, `hdmi`,
 * `jack` or `none`, and `name` is the product name of a USB sound device,
 * `HDMI0`, `HDMI1` or `Headphone jack`, empty for `none`. Pure, so
 * `pi_readings_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_BOARD_PI_READINGS_HPP_
#define PRVSLY_INTERFACE_ADMIN_BOARD_PI_READINGS_HPP_

#include "core/sound/sound_state.hpp"
#include "host/system.h"
#include "interface/admin-board/board_source.hpp"
#include "interface/admin-frame/platform.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <cstdint>
#include <optional>
#include <string_view>

namespace prvsly::admin {

/// The chip's temperature from which a Pi 5 begins to slow itself down: `80` degrees Celsius. The answer carries it, so the page marks the temperature that a notification (`WorthSaying()`) is raised for.
inline constexpr int kTemperatureLimitCelsius = 80;

/// The bit of the firmware's word that is the first of the four that say what is happening now: `0`. They are, in order, under-voltage, frequency capped, throttled and temperature limit.
inline constexpr unsigned kThrottledNowFirstBit = 0;

/// The bit that is the first of the four that say what has happened since the board started: `16`. They are the same four causes in the same order.
inline constexpr unsigned kThrottledSinceBootFirstBit = 16;

/// The places after the point of the supply voltage in the answer: `3`, whole millivolts. The page shows two of them.
inline constexpr unsigned kSupplyPlaces = 3;

/// Everything `GET /api/pi` tells, read at one moment.
struct PiReadings {
  std::string_view product;                    ///< The name of the product the build is, such as `Previously BM`; empty by default.
  std::string_view version;                    ///< The version of the build, such as `1.4.0`; empty by default.
  std::string_view model;                      ///< The machine's description; empty where it does not say, which is `null` in the answer. Empty by default.
  prvsly_board board = PRVSLY_BOARD_OTHER;     ///< Which board; `PRVSLY_BOARD_OTHER` by default, which is `null` in the answer.
  std::uint32_t uptime_seconds = 0;            ///< The seconds since the board started; `0` by default.
  std::optional<double> temperature_celsius;   ///< The chip's temperature in degrees Celsius, or none; none by default.
  std::optional<std::uint32_t> throttled;      ///< The firmware's power and heat bits (`BoardSource::Throttled()`), or none; none by default.
  std::optional<double> supply_volts;          ///< The voltage the board is supplied with (`BoardSource::SupplyVolts()`), or none on a board that cannot measure it, such as the Pi 4; none by default.
  std::optional<EmulatorReading> emulator;     ///< What the emulator has cost, or none while it does not run; none by default.
  std::optional<DiskReading> disk;             ///< The card, or none; none by default.
  std::optional<MemoryReading> memory;         ///< The memory, or none; none by default.
  std::optional<SoundState> sound;             ///< The sound output playing (`BoardSource::Sound()`), or none where the board has no sound to tell; none by default.
};

/**
 * @brief Takes the readings.
 * @param platform The machine, for the product, the version, the model and the uptime.
 * @param board The board, for the rest.
 * @return Every reading, those the board could not take as none.
 */
[[nodiscard]] PiReadings ReadPi(const Platform &platform, const BoardSource &board);

/**
 * @brief Whether the power supply is too weak right now.
 * @param throttled The firmware's power and heat bits (`BoardSource::Throttled()`).
 * @return `true` if bit `kThrottledNowFirstBit`, under-voltage now, is set; `false` if not. A weakness that has come and gone (bit `kThrottledSinceBootFirstBit`) is `false`.
 */
[[nodiscard]] bool UnderVoltageNow(std::uint32_t throttled);

/**
 * @brief Writes the answer.
 * @param body The writer; nothing is written to it yet.
 * @param readings What was read.
 */
void WritePi(json::Writer &body, const PiReadings &readings);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_BOARD_PI_READINGS_HPP_
