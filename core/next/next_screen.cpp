/**
 * @file next_screen.cpp
 * @brief The stable name of each screen: see `next_screen.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_screen.hpp"

namespace prvsly::next {

std::string_view ScreenName(Screen screen) {
  switch (screen) {
    case Screen::Other:
      return "other";
    case Screen::Workspace:
      return "workspace";
    case Screen::PowerPanel:
      return "power_panel";
  }
  return {};
}

}  // namespace prvsly::next
