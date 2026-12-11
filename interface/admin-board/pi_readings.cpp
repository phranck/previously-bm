/**
 * @file pi_readings.cpp
 * @brief What `GET /api/pi` tells: see `pi_readings.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-board/pi_readings.hpp"

#include "core/sound/sound_port.hpp"
#include "core/sound/sound_state.hpp"
#include "interface/admin-board/shared_members.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace prvsly::admin {

namespace {

constexpr std::string_view kKeyProduct = "product";                      ///< The member that gives the name of the product the build is.
constexpr std::string_view kKeyVersion = "version";                      ///< The member that gives the version of the build.
constexpr std::string_view kKeyTemperature = "temperature_c";            ///< The member that gives the temperature.
constexpr std::string_view kKeyTemperatureLimit = "temperature_limit_c"; ///< The member that gives where the temperature becomes a warning.
constexpr std::string_view kKeyThrottling = "throttling";                ///< The member that gives what the board had to do about power and heat.
constexpr std::string_view kKeyRaw = "raw";                              ///< In the throttling: the firmware's bits as a number.
constexpr std::string_view kKeyNow = "now";                              ///< In the throttling: the causes that are happening now.
constexpr std::string_view kKeySinceBoot = "since_boot";                 ///< In the throttling: the causes that have happened since the board started.
constexpr std::string_view kKeySupply = "supply_v";                      ///< The member that gives the supply voltage; `null` where the board cannot measure it.
constexpr std::string_view kKeyCrashes = "crashes";                      ///< The member that would give how often the emulator ended badly; always `null` here.
constexpr std::string_view kKeySound = "sound";                          ///< The member that gives the sound output playing; `null` where the board has no sound to tell.
constexpr std::string_view kKeyOutput = "output";                        ///< In the sound: which output plays, one of `kOutputUsb`, `kOutputHdmi`, `kOutputJack` and `kOutputNone`.
constexpr std::string_view kKeyName = "name";                            ///< In the sound: the output's name (`SoundState::name`), such as a USB sound device's product name or `HDMI0`; empty while nothing plays.
constexpr std::string_view kOutputUsb = "usb";                           ///< The output of a USB sound device (`SoundPort::Usb`): `"usb"`.
constexpr std::string_view kOutputHdmi = "hdmi";                         ///< The output of HDMI (`SoundPort::Hdmi`): `"hdmi"`.
constexpr std::string_view kOutputJack = "jack";                         ///< The output of the headphone jack (`SoundPort::HeadphoneJack`): `"jack"`.
constexpr std::string_view kOutputNone = "none";                         ///< The output while nothing plays: `"none"`.
constexpr std::string_view kKeyDisk = "disk";                            ///< The member that gives the card.
constexpr std::string_view kKeyFreeMb = "free_mb";                       ///< In the card: what is free.
constexpr std::string_view kKeyUsedPercent = "used_percent";             ///< In the card: the used share.

/// The names of the four causes a group of the firmware's bits tells, in bit order. The page keeps its words for them as `throttling.<name>`.
constexpr std::array kCauses = {std::string_view{"under-voltage"}, std::string_view{"frequency-capped"}, std::string_view{"throttled"},
                                std::string_view{"temperature-limit"}};

/// Where in `kCauses` the cause is whose bit is the one that says power is too low.
constexpr std::size_t kUnderVoltageCause = 0;

/// The places after the point of a temperature and of the emulator's share: `1`.
constexpr unsigned kReadingPlaces = 1;

/**
 * @brief Whether one cause's bit is set in a group of four.
 * @param bits The firmware's word.
 * @param first_bit The bit of the group's first cause.
 * @param cause The cause's place in the group, from `0`.
 * @return `true` if the bit is set.
 */
bool CauseSet(std::uint32_t bits, unsigned first_bit, std::size_t cause) {
  return ((bits >> (first_bit + cause)) & 1U) != 0;
}

/**
 * @brief Writes the names of the causes of one group that are set, as an array.
 * @param body The writer, after a key.
 * @param bits The firmware's word.
 * @param first_bit The bit of the group's first cause.
 */
void WriteCauses(json::Writer &body, std::uint32_t bits, unsigned first_bit) {
  body.BeginArray();
  for (std::size_t cause = 0; cause < kCauses.size(); ++cause) {
    if (CauseSet(bits, first_bit, cause)) {
      body.String(kCauses.at(cause));
    }
  }
  body.EndArray();
}

/**
 * @brief Writes the member `throttling`.
 * @param body The writer, inside an object.
 * @param throttled The firmware's bits, or none, which is written as `null`.
 */
void WriteThrottling(json::Writer &body, const std::optional<std::uint32_t> &throttled) {
  body.Key(kKeyThrottling);
  if (!throttled) {
    body.Null();
    return;
  }
  body.BeginObject();
  body.Key(kKeyRaw);
  body.Integer(*throttled);
  body.Key(kKeyNow);
  WriteCauses(body, *throttled, kThrottledNowFirstBit);
  body.Key(kKeySinceBoot);
  WriteCauses(body, *throttled, kThrottledSinceBootFirstBit);
  body.EndObject();
}

/**
 * @brief Writes the member `emulator`.
 * @param body The writer, inside an object.
 * @param emulator The reading, or none, which is written as `null`.
 *
 * The share is what the emulator used of one core since it started, so a second thread
 * can take it above `100`, and a reading too young to have a share says `0`.
 */
void WriteEmulator(json::Writer &body, const std::optional<EmulatorReading> &emulator) {
  body.Key(kKeyEmulator);
  if (!emulator) {
    body.Null();
    return;
  }
  body.BeginObject();
  body.Key(kKeyUptimeSeconds);
  body.Integer(emulator->uptime_seconds);
  body.Key(kKeyCpuPercent);
  const double average = emulator->uptime_seconds == 0 ? 0.0 : emulator->busy_seconds * static_cast<double>(kPercentOfAll) / static_cast<double>(emulator->uptime_seconds);
  body.Decimal(average, kReadingPlaces);
  body.Key(kKeyMemoryMb);
  if (emulator->memory_mb) {
    body.Integer(*emulator->memory_mb);
  } else {
    body.Null();
  }
  body.EndObject();
}

/**
 * @brief The word the page reads for a sound output.
 * @param port The output playing, or none while nothing plays.
 * @return `kOutputUsb`, `kOutputHdmi` or `kOutputJack` for @p port; `kOutputNone` for none.
 */
std::string_view OutputWord(const std::optional<SoundPort> &port) {
  if (!port) {
    return kOutputNone;
  }
  switch (*port) {
  case SoundPort::Usb:
    return kOutputUsb;
  case SoundPort::Hdmi:
    return kOutputHdmi;
  case SoundPort::HeadphoneJack:
    return kOutputJack;
  }
  return kOutputNone;
}

/**
 * @brief Writes the member `sound`.
 * @param body The writer, inside an object.
 * @param sound The sound output playing and its name, or none, which is written as `null`.
 */
void WriteSound(json::Writer &body, const std::optional<SoundState> &sound) {
  body.Key(kKeySound);
  if (!sound) {
    body.Null();
    return;
  }
  body.BeginObject();
  body.Key(kKeyOutput);
  body.String(OutputWord(sound->port));
  body.Key(kKeyName);
  body.String(sound->name.View());
  body.EndObject();
}

/**
 * @brief Writes the member `disk`.
 * @param body The writer, inside an object.
 * @param disk The card, or none, which is written as `null`.
 */
void WriteDisk(json::Writer &body, const std::optional<DiskReading> &disk) {
  body.Key(kKeyDisk);
  if (!disk) {
    body.Null();
    return;
  }
  body.BeginObject();
  body.Key(kKeyFreeMb);
  body.Integer(disk->free_mb);
  body.Key(kKeyTotalMb);
  body.Integer(disk->total_mb);
  body.Key(kKeyUsedPercent);
  body.Integer(UsedPercent(*disk));
  body.EndObject();
}

}  // namespace

PiReadings ReadPi(const Platform &platform, const BoardSource &board) {
  const MachineFacts facts = platform.Facts();
  return {.product = platform.Product(),
          .version = platform.Version(),
          .model = facts.model,
          .board = board.Board(),
          .uptime_seconds = facts.uptime_seconds,
          .temperature_celsius = board.TemperatureCelsius(),
          .throttled = board.Throttled(),
          .supply_volts = board.SupplyVolts(),
          .emulator = board.Emulator(),
          .disk = board.Disk(),
          .memory = board.Memory(),
          .sound = board.Sound()};
}

bool UnderVoltageNow(std::uint32_t throttled) { return CauseSet(throttled, kThrottledNowFirstBit, kUnderVoltageCause); }

void WritePi(json::Writer &body, const PiReadings &readings) {
  body.BeginObject();
  body.Key(kKeyProduct);
  body.String(readings.product);
  body.Key(kKeyVersion);
  body.String(readings.version);
  WriteModel(body, readings.model);
  WriteBoard(body, readings.board);
  body.Key(kKeyUptimeSeconds);
  body.Integer(readings.uptime_seconds);
  body.Key(kKeyTemperature);
  if (readings.temperature_celsius) {
    body.Decimal(*readings.temperature_celsius, kReadingPlaces);
  } else {
    body.Null();
  }
  body.Key(kKeyTemperatureLimit);
  body.Integer(kTemperatureLimitCelsius);
  WriteThrottling(body, readings.throttled);
  body.Key(kKeySupply);
  if (readings.supply_volts) {
    body.Decimal(*readings.supply_volts, kSupplyPlaces);
  } else {
    body.Null();
  }
  WriteEmulator(body, readings.emulator);
  body.Key(kKeyCrashes);
  body.Null();
  WriteSound(body, readings.sound);
  WriteDisk(body, readings.disk);
  WriteMemory(body, readings.memory);
  body.EndObject();
}

}  // namespace prvsly::admin
