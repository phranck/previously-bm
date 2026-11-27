/**
 * @file shown_board_name.cpp
 * @brief The Pi's name as a person reads it: see `shown_board_name.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/kernel/shown_board_name.hpp"

#include <array>

namespace prvsly {

const char *ShownBoardName(const char *circle_name) {
  /** One of Circle's names beside the name shown for it. */
  struct Renamed {
    /** Circle's name; empty by default, which matches no board. */
    std::string_view circle{};
    /** The name shown; empty by default. */
    const char *shown = "";
  };
  static constexpr std::array<Renamed, 4> kRenamed{{
      {.circle = kCircleNameCm4, .shown = kShownNameCm4},
      {.circle = kCircleNameCm4s, .shown = kShownNameCm4s},
      {.circle = kCircleNameCm5, .shown = kShownNameCm5},
      {.circle = kCircleNameCm5Lite, .shown = kShownNameCm5Lite},
  }};
  const std::string_view name{circle_name};
  for (const Renamed &renamed : kRenamed) {
    if (renamed.circle == name) {
      return renamed.shown;
    }
  }
  return circle_name;
}

}  // namespace prvsly
