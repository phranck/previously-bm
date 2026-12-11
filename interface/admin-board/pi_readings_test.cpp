/**
 * @file pi_readings_test.cpp
 * @brief Tests what `GET /api/pi` tells (`pi_readings.hpp`): the whole answer, the temperature, the words for power and heat, the supply voltage, the emulator, the card, the sound output playing, and every reading that cannot be had.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/sound/sound_state.hpp"
#include "core/testing/check.hpp"
#include "interface/admin-board/fixed_board.hpp"
#include "interface/admin-board/pi_readings.hpp"
#include "interface/admin-frame/fixed_platform.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::DiskReading;
using prvsly::admin::EmulatorReading;
using prvsly::admin::FixedBoard;
using prvsly::admin::FixedPlatform;
using prvsly::admin::MemoryReading;
using prvsly::admin::PiReadings;
using prvsly::admin::ReadPi;
using prvsly::admin::UnderVoltageNow;
using prvsly::admin::UsedPercent;
using prvsly::admin::WritePi;
using prvsly::json::Writer;
using prvsly::SoundPort;
using prvsly::SoundState;
using prvsly::test::Check;

constexpr const char *kName = "pi readings";
constexpr std::size_t kBufferBytes = 1024;

// What the readings of the full answer are.
constexpr std::uint32_t kUptimeSeconds = 3600;
constexpr double kTemperature = 52.1;
constexpr double kSupplyVolts = 5.0652;
constexpr std::uint32_t kUnderVoltageAndThrottledNowAndBefore = 0x50005;
constexpr std::uint32_t kBothSinceBootOnly = 0x50000;
constexpr std::uint32_t kEveryBitNamed = 0xF000F;
constexpr std::uint32_t kEmulatorUptime = 100;
constexpr double kEmulatorBusy = 90.0;
constexpr std::uint32_t kCardMb = 30000;
constexpr std::uint32_t kCardFreeMb = 20000;
constexpr std::uint32_t kMemoryMb = 8192;
constexpr std::uint32_t kMemoryAvailableMb = 7000;

/// The product string of the USB sound box that plays: `"USB Audio Device"`.
constexpr std::string_view kBox = "USB Audio Device";

/**
 * @brief The state of an output that plays.
 * @param port The output.
 * @param name Its name.
 * @return The state.
 */
SoundState Playing(SoundPort port, std::string_view name) {
  SoundState state;
  state.port = port;
  state.name << name;
  return state;
}

/** @brief The readings of a Pi 5 with everything read, its sound on a USB sound box. @return Them. */
PiReadings Everything() {
  return {.product = "Previously BM",
          .version = "1.4.0",
          .model = "Raspberry Pi 5 Model B Rev 1.0",
          .board = PRVSLY_BOARD_PI5,
          .uptime_seconds = kUptimeSeconds,
          .temperature_celsius = kTemperature,
          .throttled = kUnderVoltageAndThrottledNowAndBefore,
          .supply_volts = kSupplyVolts,
          .emulator = EmulatorReading{.busy_seconds = kEmulatorBusy, .uptime_seconds = kEmulatorUptime, .memory_mb = std::nullopt},
          .disk = DiskReading{.total_mb = kCardMb, .free_mb = kCardFreeMb},
          .memory = MemoryReading{.total_mb = kMemoryMb, .available_mb = kMemoryAvailableMb},
          .sound = Playing(SoundPort::Usb, kBox)};
}

/** @brief The answer for readings. @param readings What was read. @return The JSON; `failed` if the writer failed. */
std::string Answer(const PiReadings &readings) {
  std::array<char, kBufferBytes> buffer{};
  Writer body(buffer);
  WritePi(body, readings);
  return body.Failed() ? std::string("failed") : std::string(body.Written());
}

/** @brief Whether an answer contains a piece of JSON. @param readings What was read. @param piece The piece. @return `true` if it does. */
bool Says(const PiReadings &readings, const std::string &piece) { return Answer(readings).find(piece) != std::string::npos; }

void TestTheWholeAnswer() {
  Check(Answer(Everything()) ==
            R"({"product":"Previously BM","version":"1.4.0","model":"Raspberry Pi 5 Model B Rev 1.0","board":"pi5","uptime_seconds":3600,"temperature_c":52.1,"temperature_limit_c":80,)"
            R"("throttling":{"raw":327685,"now":["under-voltage","throttled"],"since_boot":["under-voltage","throttled"]},"supply_v":5.065,)"
            R"("emulator":{"uptime_seconds":100,"cpu_percent":90.0,"memory_mb":null},"crashes":null,"sound":{"output":"usb","name":"USB Audio Device"},)"
            R"("disk":{"free_mb":20000,"total_mb":30000,"used_percent":33},"memory":{"total_mb":8192,"available_mb":7000}})",
        kName, "the answer has the members of the Python service's, in its order");
}

void TestTheSoundIsTheOutputPlayingAndItsName() {
  PiReadings readings = Everything();
  Check(Says(readings, R"("crashes":null,"sound":{"output":"usb","name":"USB Audio Device"},"disk":)"), kName, "a USB sound device is usb, with its product name");
  readings.sound = Playing(SoundPort::Hdmi, "HDMI1");
  Check(Says(readings, R"("sound":{"output":"hdmi","name":"HDMI1"})"), kName, "HDMI is hdmi, with its port's name");
  readings.sound = Playing(SoundPort::HeadphoneJack, "Headphone jack");
  Check(Says(readings, R"("sound":{"output":"jack","name":"Headphone jack"})"), kName, "the headphone jack is jack");
  readings.sound = SoundState{};
  Check(Says(readings, R"("sound":{"output":"none","name":""})"), kName, "while nothing plays, the output is none and the name empty");
  readings.sound = Playing(SoundPort::Usb, R"(Box "7")");
  Check(Says(readings, R"("sound":{"output":"usb","name":"Box \"7\""})"), kName, "a product name is a JSON string, its quotes escaped");
  readings.sound = std::nullopt;
  Check(Says(readings, R"("crashes":null,"sound":null,"disk":)"), kName, "a board with no sound to tell has no sound at all");
}

void TestTheTemperatureComesOutAsANumber() {
  PiReadings readings = Everything();
  readings.temperature_celsius = 52.14;
  Check(Says(readings, R"("temperature_c":52.1,"temperature_limit_c":80)"), kName, "the temperature has one place after the point, and the limit travels with it");
  readings.temperature_celsius = std::nullopt;
  Check(Says(readings, R"("temperature_c":null,"temperature_limit_c":80)"), kName, "a board that cannot read it has no temperature, and the limit is still sent");
}

void TestTheSupplyVoltageIsInVoltsOrNull() {
  PiReadings readings = Everything();
  Check(Says(readings, R"("supply_v":5.065,"emulator":)"), kName, "a Pi 5's supply voltage is in volts, to the millivolt, after the throttling");
  readings.supply_volts = std::nullopt;
  Check(Says(readings, R"(},"supply_v":null,"emulator":)"), kName, "a board that cannot measure it, such as the Pi 4, has none");
}

void TestAQuietBoardReportsNothing() {
  PiReadings readings = Everything();
  readings.throttled = 0;
  Check(Says(readings, R"("throttling":{"raw":0,"now":[],"since_boot":[]})"), kName, "a quiet board reports nothing, with the raw number");
}

void TestWhatThisMachineActuallySaid() {
  PiReadings readings = Everything();
  readings.throttled = kBothSinceBootOnly;
  Check(Says(readings, R"("now":[],"since_boot":["under-voltage","throttled"])"), kName, "bits 16 and 18 are under-voltage and throttling since the board started, and nothing now");
}

void TestSomethingHappeningNowIsKeptApartFromSomethingThatDid() {
  PiReadings readings = Everything();
  readings.throttled = 0x00000001;
  Check(Says(readings, R"("now":["under-voltage"],"since_boot":[])"), kName, "a problem now is not a problem since the start");
  readings.throttled = 0x00010000;
  Check(Says(readings, R"("now":[],"since_boot":["under-voltage"])"), kName, "and one that happened once is not a problem now");
}

void TestEveryBitThatIsNamedIsRead() {
  PiReadings readings = Everything();
  readings.throttled = kEveryBitNamed;
  const std::string four = R"(["under-voltage","frequency-capped","throttled","temperature-limit"])";
  Check(Says(readings, R"("now":)" + four + R"(,"since_boot":)" + four), kName, "all four causes are named in each half, in bit order");
  readings.throttled = ~kEveryBitNamed;
  Check(Says(readings, R"("now":[],"since_boot":[])"), kName, "the bits in between are not causes");
  readings.throttled = std::nullopt;
  Check(Says(readings, R"("throttling":null)"), kName, "a board that cannot be asked has no throttling at all");
}

void TestTheEmulatorIsItsAverageSinceItStarted() {
  PiReadings readings = Everything();
  readings.emulator = EmulatorReading{.busy_seconds = 150.0, .uptime_seconds = 100, .memory_mb = 314};
  Check(Says(readings, R"("emulator":{"uptime_seconds":100,"cpu_percent":150.0,"memory_mb":314})"), kName, "a second thread takes the share above a hundred, and its memory is told");
  readings.emulator = EmulatorReading{.busy_seconds = 1.0, .uptime_seconds = 0, .memory_mb = std::nullopt};
  Check(Says(readings, R"("emulator":{"uptime_seconds":0,"cpu_percent":0.0,"memory_mb":null})"), kName, "an emulator that has just started has used nothing yet, not a share of zero seconds");
  readings.emulator = std::nullopt;
  Check(Says(readings, R"("emulator":null)"), kName, "no emulator is not an error");
}

void TestTheCardIsItsRoomAndItsUsedShare() {
  Check(UsedPercent({.total_mb = 30000, .free_mb = 20000}) == 33, kName, "a third used reads 33");
  Check(UsedPercent({.total_mb = 200, .free_mb = 99}) == 51 && UsedPercent({.total_mb = 200, .free_mb = 101}) == 50, kName, "a half rounds up");
  Check(UsedPercent({.total_mb = 100, .free_mb = 0}) == 100 && UsedPercent({.total_mb = 100, .free_mb = 100}) == 0, kName, "full and empty read 100 and 0");
  Check(UsedPercent({.total_mb = 0, .free_mb = 0}) == 0, kName, "a card of no size is not a division by zero");
  Check(UsedPercent({.total_mb = 100, .free_mb = 200}) == 0, kName, "more free than there is reads as empty");
  PiReadings readings = Everything();
  readings.disk = std::nullopt;
  Check(Says(readings, R"("disk":null,"memory":)"), kName, "a card that cannot be read is null");
}

void TestTheMemoryAndTheBoardAreNullWhenUnknown() {
  PiReadings readings = Everything();
  readings.memory = std::nullopt;
  readings.board = PRVSLY_BOARD_OTHER;
  readings.model = {};
  Check(Says(readings, R"("model":null,"board":null)") && Says(readings, R"("memory":null})"), kName, "a model, a board and a memory that are not known are null");
}

void TestABoardThatTellsNothingAnswersEveryMember() {
  PiReadings nothing;
  Check(Answer(nothing) ==
            R"({"product":"","version":"","model":null,"board":null,"uptime_seconds":0,"temperature_c":null,"temperature_limit_c":80,"throttling":null,"supply_v":null,)"
            R"("emulator":null,"crashes":null,"sound":null,"disk":null,"memory":null})",
        kName, "a board that tells nothing still answers every member, and the kernel has no record of crashes to report");
}

void TestUnderVoltageNowIsBitZeroOnly() {
  Check(UnderVoltageNow(1) && UnderVoltageNow(kUnderVoltageAndThrottledNowAndBefore), kName, "power too weak now is bit 0");
  Check(!UnderVoltageNow(0) && !UnderVoltageNow(kBothSinceBootOnly) && !UnderVoltageNow(0xFFFE), kName, "weakness that has come and gone, or any other bit, is not");
}

void TestReadingTakesEveryReadingFromTheMachineAndTheBoard() {
  FixedPlatform platform;
  FixedBoard board;
  board.SetBoard(PRVSLY_BOARD_CM4);
  board.SetTemperature(kTemperature);
  board.SetThrottled(kBothSinceBootOnly);
  board.SetSupplyVolts(kSupplyVolts);
  board.SetEmulator(EmulatorReading{.busy_seconds = 1.0, .uptime_seconds = 2, .memory_mb = 3});
  board.SetSound(Playing(SoundPort::Usb, kBox));
  const PiReadings readings = ReadPi(platform, board);
  Check(readings.product == "Test Product" && readings.version == "1.2.3-test" && readings.model == "Test Machine" && readings.uptime_seconds == 42, kName,
        "the product, its version, the model and the uptime come from the machine");
  Check(readings.board == PRVSLY_BOARD_CM4 && readings.temperature_celsius == kTemperature && readings.throttled == kBothSinceBootOnly &&
            readings.supply_volts == kSupplyVolts,
        kName, "the board, its temperature, its power bits and its supply voltage come from the board");
  Check(readings.emulator && readings.emulator->uptime_seconds == 2 && readings.disk && readings.memory, kName, "and so do the emulator, the card and the memory");
  Check(readings.sound && readings.sound->port == SoundPort::Usb && readings.sound->name.View() == kBox, kName, "and the sound output playing");
  board.SetDisk(std::nullopt);
  board.SetMemory(std::nullopt);
  board.SetEmulator(std::nullopt);
  board.SetSound(std::nullopt);
  board.SetSupplyVolts(std::nullopt);
  const PiReadings blank = ReadPi(platform, board);
  Check(!blank.emulator && !blank.disk && !blank.memory && !blank.sound && !blank.supply_volts, kName, "a reading the board cannot take stays none");
}

}  // namespace

int main() {
  TestTheWholeAnswer();
  TestTheTemperatureComesOutAsANumber();
  TestTheSupplyVoltageIsInVoltsOrNull();
  TestAQuietBoardReportsNothing();
  TestWhatThisMachineActuallySaid();
  TestSomethingHappeningNowIsKeptApartFromSomethingThatDid();
  TestEveryBitThatIsNamedIsRead();
  TestTheEmulatorIsItsAverageSinceItStarted();
  TestTheCardIsItsRoomAndItsUsedShare();
  TestTheMemoryAndTheBoardAreNullWhenUnknown();
  TestTheSoundIsTheOutputPlayingAndItsName();
  TestABoardThatTellsNothingAnswersEveryMember();
  TestUnderVoltageNowIsBitZeroOnly();
  TestReadingTakesEveryReadingFromTheMachineAndTheBoard();
  return prvsly::test::Finish();
}
