/**
 * @file activity_readings.cpp
 * @brief What Activity Monitor draws: see `activity_readings.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-board/activity_readings.hpp"

#include "interface/admin-board/shared_members.hpp"

#include <span>

namespace prvsly::admin {

namespace {

constexpr std::string_view kKeyLoad = "load";              ///< The member that gives the load.
constexpr std::string_view kKeyOne = "one";                ///< In the load: the last minute.
constexpr std::string_view kKeyFive = "five";              ///< In the load: the last five minutes.
constexpr std::string_view kKeyFifteen = "fifteen";        ///< In the load: the last fifteen minutes.
constexpr std::string_view kKeyCores = "cores";            ///< The member that gives what each core does, and in the load how many cores the figures are read against.

/**
 * @brief Writes the member `load`.
 * @param body The writer, inside an object.
 * @param load The load, or none, which is written as `null`.
 */
void WriteLoad(json::Writer &body, const std::optional<LoadReading> &load) {
  body.Key(kKeyLoad);
  if (!load) {
    body.Null();
    return;
  }
  body.BeginObject();
  body.Key(kKeyOne);
  body.Decimal(load->one, kLoadPlaces);
  body.Key(kKeyFive);
  body.Decimal(load->five, kLoadPlaces);
  body.Key(kKeyFifteen);
  body.Decimal(load->fifteen, kLoadPlaces);
  body.Key(kKeyCores);
  body.Integer(static_cast<std::int64_t>(load->cores));
  body.EndObject();
}

/**
 * @brief Writes the member `emulator`.
 * @param body The writer, inside an object.
 * @param emulator What it costs, or none, which is written as `null`.
 */
void WriteEmulatorCost(json::Writer &body, const std::optional<EmulatorCost> &emulator) {
  body.Key(kKeyEmulator);
  if (!emulator) {
    body.Null();
    return;
  }
  body.BeginObject();
  body.Key(kKeyCpuPercent);
  if (emulator->cpu_percent) {
    body.Decimal(*emulator->cpu_percent, kSharePlaces);
  } else {
    body.Null();
  }
  body.Key(kKeyMemoryMb);
  if (emulator->memory_mb) {
    body.Integer(*emulator->memory_mb);
  } else {
    body.Null();
  }
  body.Key(kKeyUptimeSeconds);
  body.Integer(emulator->uptime_seconds);
  body.EndObject();
}

}  // namespace

ActivityRest ReadRest(const Platform &platform, const BoardSource &board, const LoadAverage &load, ActivitySampler &sampler, double now) {
  return {.model = platform.Facts().model,
          .board = board.Board(),
          .load = load.Reading(),
          .memory = board.Memory(),
          .emulator = sampler.Emulator(board, now)};
}

void WriteRestMembers(json::Writer &body, const ActivityRest &rest) {
  WriteModel(body, rest.model);
  WriteBoard(body, rest.board);
  WriteLoad(body, rest.load);
  WriteMemory(body, rest.memory);
  WriteEmulatorCost(body, rest.emulator);
}

void WriteCoresMember(json::Writer &body, const std::optional<CoreShares> &cores) {
  body.Key(kKeyCores);
  if (!cores) {
    body.Null();
    return;
  }
  body.BeginArray();
  for (const double percent : std::span(cores->percent).first(cores->count)) {
    body.Decimal(percent, kSharePlaces);
  }
  body.EndArray();
}

}  // namespace prvsly::admin
