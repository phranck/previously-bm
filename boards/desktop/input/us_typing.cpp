/**
 * @file us_typing.cpp
 * @brief Text typed on a US keyboard: see `us_typing.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/input/us_typing.hpp"

#include "core/input/us_layout.hpp"
#include "core/input/usages.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace prvsly::desktop {

namespace {

/// The frames `Typist::Step()` waits after a press or a release: `2`, so a
/// key is held for three frames and let go for three, about as fast as a
/// quick typist and slow enough for the NeXT's keyboard to see every key.
/// A larger value types slower.
constexpr unsigned kFramesBetweenSteps = 2;
/// A script's way of writing Return: `"\\n"`, a backslash and an n, which
/// `Typist::Start()` turns into `'\n'`, since a script's line can hold no
/// line end.
constexpr std::string_view kScriptReturn = "\\n";

/**
 * @brief Queues a key change.
 * @param input Where it goes.
 * @param usage The key.
 * @param pressed Pressed rather than let go.
 */
void Send(SimInput &input, std::uint8_t usage, bool pressed) {
  (void)input.Push({.usage = usage, .pressed = pressed});  // a full queue loses it, as a keyboard's would
}

}  // namespace

void Typist::Start(std::string_view text) {
  m_Keys.clear();
  for (std::size_t index = 0; index < text.size(); ++index) {
    if (text.substr(index).starts_with(kScriptReturn)) {
      m_Keys.push_back('\n');
      ++index;
    } else if (input::UsKey(text.at(index))) {
      m_Keys.push_back(text.at(index));
    }
  }
  m_nPosition = 0;
  m_bHeld = false;
  m_nWait = 0;
}

void Typist::Step(SimInput &input) {
  if (!Typing()) {
    return;
  }
  if (m_nWait > 0) {
    --m_nWait;
    return;
  }
  m_nWait = kFramesBetweenSteps;
  const input::TypedKey key = input::UsKey(m_Keys.at(m_nPosition)).value_or(input::TypedKey{});
  if (m_bHeld) {
    Send(input, key.usage, false);
    if (key.shift) {
      Send(input, PRVSLY_USAGE_LEFT_SHIFT, false);
    }
    m_bHeld = false;
    ++m_nPosition;
    return;
  }
  if (key.shift) {
    Send(input, PRVSLY_USAGE_LEFT_SHIFT, true);
  }
  Send(input, key.usage, true);
  m_bHeld = true;
}

}  // namespace prvsly::desktop
