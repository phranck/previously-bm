/**
 * @file shared_members.cpp
 * @brief The members both answers give: see `shared_members.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-board/shared_members.hpp"

#include "interface/admin-board/board_name.hpp"

namespace prvsly::admin {

namespace {

constexpr std::string_view kKeyModel = "model";                    ///< The member that describes the machine.
constexpr std::string_view kKeyBoard = "board";                    ///< The member that names the board's picture.
constexpr std::string_view kKeyMemory = "memory";                  ///< The member that gives the memory.
constexpr std::string_view kKeyMemoryAvailable = "available_mb";   ///< In the memory: what is left.

}  // namespace

void WriteModel(json::Writer &body, std::string_view model) {
  body.Key(kKeyModel);
  if (model.empty()) {
    body.Null();
  } else {
    body.String(model);
  }
}

void WriteBoard(json::Writer &body, prvsly_board board) {
  body.Key(kKeyBoard);
  const std::string_view name = BoardName(board);
  if (name.empty()) {
    body.Null();
  } else {
    body.String(name);
  }
}

void WriteMemory(json::Writer &body, const std::optional<MemoryReading> &memory) {
  body.Key(kKeyMemory);
  if (!memory) {
    body.Null();
    return;
  }
  body.BeginObject();
  body.Key(kKeyTotalMb);
  body.Integer(memory->total_mb);
  body.Key(kKeyMemoryAvailable);
  body.Integer(memory->available_mb);
  body.EndObject();
}

}  // namespace prvsly::admin
