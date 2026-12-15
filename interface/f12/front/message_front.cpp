/**
 * @file message_front.cpp
 * @brief The Cockpit's messages on the emulator's thread: why the NeXT
 *        stopped, and that no drive holds the disk it starts from, in an
 *        attention panel on the desk alone.
 *
 * Every kernel and the desktop simulator show them so
 * (`prvsly_front_stopped()` and `prvsly_front_no_start_disk()` in
 * `emulator/previous/machine/front_calls.h`), as phranck approved them on
 * November 1, 2026 (`docs/f12-mockup/desk.html`). A message's picture takes
 * the NeXT's place on the display, the desk without the menu and the
 * attention panel over it (`menu_message.hpp`), and NeXTSTEP's arrow
 * follows the mouse over it (`front_picture.hpp`). It is drawn again as the
 * keyboard's ring moves.
 *
 * Why the NeXT stopped: Switch NeXT On and Restart NeXT end it for the NeXT
 * to start again. Power Off Previously and Restart Previously ask for the Pi
 * to switch off or restart. Previously Menu... opens the menu on the Machine
 * panel and F12 opens the menu; once it closes the NeXT starts again, or
 * after Previous stopped the message shows again.
 *
 * No Start Disk, with its words from `NoStartDiskMessage()`: Start NeXT ends
 * it for the NeXT to start as it is set. Previously Menu... opens the menu
 * on the Disks panel and F12 opens the menu; once it closes the message ends
 * for the disk to be looked for again.
 *
 * A request, from the web UI or a message, ends each of them at once
 * (`prvsly_next_pending_requests()`). Without the memory for the picture,
 * which the log hears, nothing is shown, and the front calls answer so.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/front_calls.h"

#include "emulator/previous/machine/cockpit.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "host/input.h"
#include "interface/f12/front/front_picture.hpp"
#include "interface/f12/menu_layout.hpp"
#include "interface/f12/menu_message.hpp"
#include "interface/f12/menu_picture.hpp"
#include "interface/f12/front/menu_run.hpp"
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
  Done,   ///< The message is answered: it ends.
};

/** @brief What a round asks for, and the reply that asked it. */
struct Round {
  Next next = Next::Stay;      ///< What it asks for; nothing by default.
  Reply reply = Reply::None;   ///< The reply that asked it; none by default.
};

/**
 * @brief The stronger of two rounds.
 * @param round The round so far.
 * @param other Another.
 * @return @p other where it asks for more than @p round, otherwise @p round.
 */
Round Stronger(Round round, Round other) { return other.next > round.next ? other : round; }

/**
 * @brief Draws the message as its ring stands, and the arrow over it.
 * @param message The message.
 * @param input Where its ring is.
 */
void Draw(const Message &message, const MessageInput &input) {
  FrontPicture &picture = ThePicture();
  nextstep::Canvas canvas = picture.Canvas();
  DrawMessagePicture(canvas, message.layout, message.panel, input.ActingFocused());
  picture.DrawPointer();
}

/**
 * @brief Does what a reply asks.
 * @param reply The reply.
 * @param message The message, for what follows the menu.
 * @return `Next::Done` for Switch NeXT On, Restart NeXT and Start NeXT, and
 *         for the menu closed where the message ends with it;
 *         `Next::Again` for the menu closed where the message shows again
 *         (`Message::again_after_menu`); `Next::Draw` for the ring moved;
 *         `Next::Stay` for Power Off Previously and Restart Previously,
 *         whose request the next round finds, and for nothing.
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
      RunMenu(PanelId::Machine);
      break;
    case Reply::DisksPanel:
      RunMenu(PanelId::Disks);
      break;
    case Reply::Menu:
      RunMenu(std::nullopt);
      break;
    default:
      return Next::Stay;
  }
  return message.again_after_menu ? Next::Again : Next::Done;
}

/**
 * @brief Takes the keys pressed since the last round.
 * @param message The message.
 * @param input Its ring, which a key moves.
 * @return The strongest of what they ask for, with its reply; a round that
 *         asks nothing without any. The keys after one that answers are left
 *         for the NeXT.
 */
Round TakeKeys(const Message &message, MessageInput &input) {
  Round round;
  int usage = 0;
  int pressed = 0;
  while (round.next < Next::Again && prvsly_key_event(&usage, &pressed) != 0) {
    if (pressed != 0) {
      const Reply reply = input.Key(static_cast<unsigned>(usage));
      round = Stronger(round, {.next = Answer(reply, message), .reply = reply});
    }
  }
  return round;
}

/**
 * @brief Shows a message until it is answered.
 *
 * Its picture takes the NeXT's place on the display, and NeXTSTEP's arrow
 * follows the mouse over it (`front_picture.hpp`). It is drawn again as the
 * keyboard's ring moves, and shown again after a menu it opened where the
 * message says so.
 *
 * @param message The message.
 * @return The reply that ended it; `Reply::None` where a request ended it
 *         (`prvsly_next_pending_requests()`).
 */
Reply RunMessage(const Message &message) {
  FrontPicture &picture = ThePicture();
  MessageInput input(message);
  Draw(message, input);
  picture.Show();
  Reply ended = Reply::None;
  for (;;) {
    prvsly_next_idle();
    if (prvsly_next_pending_requests() != 0) {
      break;
    }
    Round round = TakeKeys(message, input);
    if (round.next < Next::Again) {
      if (const std::optional<nextstep::Point> tip = picture.TakeClick()) {
        const Reply reply = input.Click(picture.Area(), *tip);
        round = Stronger(round, {.next = Answer(reply, message), .reply = reply});
      }
    }
    if (round.next == Next::Stay && cockpit::channel.Take() == cockpit::Action::Open) {
      round = {.next = Answer(Reply::Menu, message), .reply = Reply::Menu};
    }
    if (round.next == Next::Done) {
      ended = round.reply;
      break;
    }
    if (round.next != Next::Stay) {
      Draw(message, input);
    }
    if (round.next == Next::Again) {
      picture.Show();
    }
    FrontPicture::Present();
  }
  picture.Hide();
  return ended;
}

}  // namespace

}  // namespace prvsly::f12

extern "C" int prvsly_front_stopped(enum prvsly_stop stop, const char *why) {
  if (prvsly::f12::ThePicture().Pixels().empty()) {
    return 0;
  }
  prvsly::f12::RunMessage(prvsly::f12::MessageFor(stop, why != nullptr ? std::string_view{why} : std::string_view{}));
  return 1;
}

extern "C" enum prvsly_start_answer prvsly_front_no_start_disk(enum prvsly_start_disk disk) {
  if (prvsly::f12::ThePicture().Pixels().empty()) {
    return PRVSLY_START_NO_MESSAGE;
  }
  const prvsly::f12::Reply ended = prvsly::f12::RunMessage(prvsly::f12::NoStartDiskMessage(disk));
  return ended == prvsly::f12::Reply::SwitchOn ? PRVSLY_START_AS_SET : PRVSLY_START_LOOK_AGAIN;
}
