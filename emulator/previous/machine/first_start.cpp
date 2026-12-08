/**
 * @file first_start.cpp
 * @brief The wait for a card's first start, and the machine it sets: see
 *        `RunFirstStart()` in `machine_internal.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_dialog.hpp"
#include "core/next/next_images.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/input/next_input.h"
#include "emulator/previous/machine/front_calls.h"
#include "emulator/previous/machine/machine_internal.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/next_settings.hpp"
#include "emulator/previous/machine/state.hpp"
#include "host/first_start.h"
#include "host/log.h"

#include <array>
#include <string_view>

namespace prvsly::machine {

namespace {

/// What starts a path from the card's root: `'/'`, which the path as
/// Previous's settings hold it puts the card's root in place of.
constexpr char kCardRoot = '/';

/**
 * @brief Whether the first start has put its disk on the card.
 * @param start Where the first start is read into.
 * @return `true` once it reads as done; `false` while it is under way, and
 *         where there is none.
 */
bool FirstStartDone(prvsly_first_start &start) { return prvsly_first_start_read(&start) != 0 && start.phase == PRVSLY_FIRST_START_DONE; }

/**
 * @brief Whether a first start is still under way.
 * @param start Where the first start is read into.
 * @return `true` while one reads as neither done nor over.
 */
bool FirstStartUnderWay(prvsly_first_start &start) { return prvsly_first_start_read(&start) != 0 && start.phase != PRVSLY_FIRST_START_DONE; }

}  // namespace

void RunFirstStart() {
  prvsly_first_start start{};
  if (!FirstStartUnderWay(start)) {
    return;
  }
  SetDialog(next::Dialog::FirstStart);
  prvsly_log("the first start fetches the NeXT's system before the NeXT starts");
  if (prvsly_front_first_start() == 0) {
    while (FirstStartUnderWay(start)) {
      prvsly_next_idle();
    }
  }
  prvsly_next_release_keys();
  HandleRequests();
  if (!FirstStartDone(start)) {
    return;
  }
  const std::string_view disk{start.disk};
  TextLine relative;
  relative << (disk.starts_with(kCardRoot) ? disk.substr(1) : disk);
  std::array<char, next::kCardPathBytes> path{};
  prvsly_next_card_path(path.data(), static_cast<unsigned>(path.size()), "", relative.CString());
  SetFirstStartMachine(path.data());
  NoteSettingsChanged();
  TextLine line;
  line << "the first start set the NeXT to start from " << path.data();
  prvsly_log(line.CString());
}

}  // namespace prvsly::machine
