/**
 * @file message_front.cpp
 * @brief The F12 menu's messages on the emulator's thread: see
 *        `message_front.h`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/message_front.h"

#include "emulator/previous/machine/next_machine.h"
#include "host/input.h"
#include "interface/f12/front_picture.hpp"
#include "interface/f12/menu_layout.hpp"
#include "interface/f12/menu_message.hpp"
#include "interface/f12/menu_picture.hpp"
#include "interface/f12/menu_run.hpp"
#include "interface/nextstep/canvas.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string_view>

namespace prvsly::f12 {

namespace {

/** @brief What a round of the message asks for, the strongest last. */
enum class Next : std::uint8_t {
  Stay,   ///< Nothing changed on the screen; the default.
  Draw,   ///< The picture is drawn again.
  Again,  ///< The menu closed over it: the picture is drawn and shown again.
  Done,   ///< The message is answered: the NeXT is to start again.
};

/**
 * @brief Draws the message as its ring stands, and the arrow over it.
 * @param message The message.
 * @param input Where its ring is.
 */
void Draw(const Message &message, const MessageInput &input) {
  FrontPicture &picture = ThePicture();
  nextstep::Canvas canvas = picture.Canvas();
  DrawMessagePicture(canvas, MessageLayout(message.stop), message.panel, input.ActingFocused());
  picture.DrawPointer();
}

/**
 * @brief Does what a reply asks.
 * @param reply The reply.
 * @param message The message, for why the NeXT stopped.
 * @return `Next::Done` for Switch NeXT On and Restart NeXT, and for the
 *         menu closed after the NeXT switched itself off or halted;
 *         `Next::Again` for the menu closed after Previous stopped;
 *         `Next::Draw` for the ring moved; `Next::Stay` for Power Off
 *         Previously and Restart Previously, whose request the next round
 *         finds, and for nothing.
 */
Next Answer(Reply reply, const Message &message) {
  switch (reply) {
    case Reply::Moved:
      return Next::Draw;
    case Reply::SwitchOn:
      return Next::Done;
    case Reply::PowerOff:
      prvsly_next_request_power(PRVSLY_POWER_OFF);
      return Next::Stay;
    case Reply::RestartPreviously:
      prvsly_next_request_power(PRVSLY_POWER_RESTART);
      return Next::Stay;
    case Reply::MachinePanel:
    case Reply::Menu:
      RunMenu(reply == Reply::MachinePanel ? std::optional<PanelId>{PanelId::Machine} : std::nullopt);
      // After Previous stopped there is no NeXT to start again.
      return message.stop == PRVSLY_STOP_PREVIOUS ? Next::Again : Next::Done;
    default:
      return Next::Stay;
  }
}

/**
 * @brief Takes the keys pressed since the last round.
 * @param message The message.
 * @param input Its ring, which a key moves.
 * @return The strongest of what they ask for; `Next::Stay` without any. The
 *         keys after one that answers are left for the NeXT.
 */
Next TakeKeys(const Message &message, MessageInput &input) {
  Next next = Next::Stay;
  int usage = 0;
  int pressed = 0;
  while (next < Next::Again && prvsly_key_event(&usage, &pressed) != 0) {
    if (pressed != 0) {
      next = std::max(next, Answer(input.Key(static_cast<unsigned>(usage)), message));
    }
  }
  return next;
}

}  // namespace

}  // namespace prvsly::f12

extern "C" int prvsly_f12_stopped(enum prvsly_stop stop, const char *why) {
  using prvsly::f12::Next;
  prvsly::f12::FrontPicture &picture = prvsly::f12::ThePicture();
  if (picture.Pixels().empty()) {
    return 0;
  }
  const prvsly::f12::Message message = prvsly::f12::MessageFor(stop, why != nullptr ? std::string_view{why} : std::string_view{});
  prvsly::f12::MessageInput input(message);
  prvsly::f12::Draw(message, input);
  picture.Show();
  for (;;) {
    prvsly_next_idle();
    if (prvsly_next_pending_requests() != 0) {
      break;
    }
    Next next = prvsly::f12::TakeKeys(message, input);
    if (next < Next::Again) {
      if (const std::optional<prvsly::nextstep::Point> tip = picture.TakeClick()) {
        next = std::max(next, prvsly::f12::Answer(input.Click(*tip), message));
      }
    }
    if (next == Next::Done) {
      break;
    }
    if (next != Next::Stay) {
      prvsly::f12::Draw(message, input);
    }
    if (next == Next::Again) {
      picture.Show();
    }
    prvsly::f12::FrontPicture::Present();
  }
  prvsly::f12::FrontPicture::Hide();
  return 1;
}
