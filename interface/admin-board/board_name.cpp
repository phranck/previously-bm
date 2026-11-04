/**
 * @file board_name.cpp
 * @brief The names of the boards: see `board_name.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-board/board_name.hpp"

namespace prvsly::admin {

std::string_view BoardName(prvsly_board board) {
  switch (board) {
    case PRVSLY_BOARD_PI4:
      return kNamePi4;
    case PRVSLY_BOARD_PI5:
      return kNamePi5;
    case PRVSLY_BOARD_CM4:
      return kNameCm4;
    case PRVSLY_BOARD_CM5:
      return kNameCm5;
    case PRVSLY_BOARD_OTHER:
      break;
  }
  return {};
}

}  // namespace prvsly::admin
