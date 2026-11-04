/**
 * @file activity_readings_test.cpp
 * @brief Tests what Activity Monitor draws (`activity_readings.hpp`): the members of the rest and of the cores, with and without a reading, and how the readings are taken.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-board/activity_readings.hpp"
#include "interface/admin-board/fixed_board.hpp"
#include "interface/admin-frame/fixed_platform.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <string>

namespace {

using prvsly::admin::ActivityRest;
using prvsly::admin::ActivitySampler;
using prvsly::admin::CoreShares;
using prvsly::admin::CoreTime;
using prvsly::admin::EmulatorCost;
using prvsly::admin::EmulatorReading;
using prvsly::admin::FixedBoard;
using prvsly::admin::FixedPlatform;
using prvsly::admin::kLoadSampleSeconds;
using prvsly::admin::LoadAverage;
using prvsly::admin::LoadReading;
using prvsly::admin::MemoryReading;
using prvsly::json::Writer;
using prvsly::test::Check;

constexpr const char *kName = "activity readings";
constexpr std::size_t kBufferBytes = 1024;
constexpr double kStart = 1000.0;

/** @brief Writes one object whose members a function writes. @param members Writes them. @return The JSON. */
template <typename Members>
std::string Object(Members members) {
  std::array<char, kBufferBytes> buffer{};
  Writer body(buffer);
  body.BeginObject();
  members(body);
  body.EndObject();
  return body.Failed() ? std::string("failed") : std::string(body.Written());
}

/** @brief The rest of a Pi 5 with everything read. @return It. */
ActivityRest Everything() {
  return {.model = "Raspberry Pi 5 Model B Rev 1.0",
          .board = PRVSLY_BOARD_PI5,
          .load = LoadReading{.one = 0.5, .five = 0.25, .fifteen = 0.125, .cores = 4},
          .memory = MemoryReading{.total_mb = 8192, .available_mb = 7000},
          .emulator = EmulatorCost{.cpu_percent = 31.46, .memory_mb = 314, .uptime_seconds = 100}};
}

void TestTheRestHasTheMembersOfTheirService() {
  Check(Object([](Writer &body) { prvsly::admin::WriteRestMembers(body, Everything()); }) ==
            R"({"model":"Raspberry Pi 5 Model B Rev 1.0","board":"pi5","load":{"one":0.50,"five":0.25,"fifteen":0.13,"cores":4},)"
            R"("memory":{"total_mb":8192,"available_mb":7000},"emulator":{"cpu_percent":31.5,"memory_mb":314,"uptime_seconds":100}})",
        kName, "the rest has the model, the board, the load with two places, the memory and the emulator with one place after the point");
}

void TestWhatCannotBeReadIsNull() {
  const ActivityRest nothing;
  Check(Object([&nothing](Writer &body) { prvsly::admin::WriteRestMembers(body, nothing); }) == R"({"model":null,"board":null,"load":null,"memory":null,"emulator":null})", kName,
        "a board that tells nothing gives every member as a gap");
  ActivityRest first = Everything();
  first.emulator = EmulatorCost{.cpu_percent = std::nullopt, .memory_mb = std::nullopt, .uptime_seconds = 0};
  Check(Object([&first](Writer &body) { prvsly::admin::WriteRestMembers(body, first); }).ends_with(R"("emulator":{"cpu_percent":null,"memory_mb":null,"uptime_seconds":0}})"), kName,
        "an emulator's first reading has no share and a memory the board cannot tell is a gap, and its uptime is still told");
}

void TestTheCoresAreTheirSharesInOrder() {
  CoreShares shares{.count = 3};
  shares.percent = {12.34, 100.0, 0.0};
  Check(Object([&shares](Writer &body) { prvsly::admin::WriteCoresMember(body, shares); }) == R"({"cores":[12.3,100.0,0.0]})", kName,
        "every core has its share with one place after the point, as many as the board has");
  Check(Object([](Writer &body) { prvsly::admin::WriteCoresMember(body, std::nullopt); }) == R"({"cores":null})", kName, "cores that cannot be compared are a gap");
}

void TestReadingTakesEachFromWhereItIsKept() {
  FixedPlatform platform;
  FixedBoard board;
  board.SetBoard(PRVSLY_BOARD_PI4);
  board.SetMemory(MemoryReading{.total_mb = 4096, .available_mb = 1000});
  board.SetEmulator(EmulatorReading{.busy_seconds = 1.0, .uptime_seconds = 7, .memory_mb = 50});
  const std::array<CoreTime, 2> cores{{{.busy_seconds = 0, .total_seconds = 10}, {.busy_seconds = 0, .total_seconds = 10}}};
  board.SetCores(cores);
  LoadAverage load;
  load.Update(kStart, board);
  load.Update(kStart + kLoadSampleSeconds, board);
  ActivitySampler sampler;
  const ActivityRest rest = prvsly::admin::ReadRest(platform, board, load, sampler, kStart);
  Check(rest.model == "Test Machine" && rest.board == PRVSLY_BOARD_PI4, kName, "the model comes from the machine and the board from the board");
  Check(rest.memory && rest.memory->total_mb == 4096 && rest.load && rest.load->cores == 2, kName, "the memory comes from the board and the load from the load average");
  Check(rest.emulator && rest.emulator->uptime_seconds == 7 && !rest.emulator->cpu_percent && rest.emulator->memory_mb == 50, kName,
        "the emulator comes from the sampler, which has no share before it has been asked twice");
}

}  // namespace

int main() {
  TestTheRestHasTheMembersOfTheirService();
  TestWhatCannotBeReadIsNull();
  TestTheCoresAreTheirSharesInOrder();
  TestReadingTakesEachFromWhereItIsKept();
  return prvsly::test::Finish();
}
