/**
 * @file shown_screen.cpp
 * @brief Which of the pictures a test waits for the NeXT's picture shows: see
 *        `shown_screen.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/shown_screen.hpp"

#include <algorithm>

namespace prvsly::machine {

next::Screen ScreenOf(const Rgb565Area &picture, const ScreenParts &parts) {
  // The title bar stands at the top left while the Workspace is in front and
  // nowhere otherwise, so only that corner is compared.
  const Rgb565Area corner{.pixels = picture.pixels,
                          .pitch = picture.pitch,
                          .width = std::min(picture.width, parts.workspace_title.width),
                          .height = std::min(picture.height, parts.workspace_title.height)};
  if (ContainsPart(corner, parts.workspace_title)) {
    return next::Screen::Workspace;
  }
  return ContainsPart(picture, parts.power_panel_title) ? next::Screen::PowerPanel : next::Screen::Other;
}

}  // namespace prvsly::machine
