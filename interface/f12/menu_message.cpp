/**
 * @file menu_message.cpp
 * @brief The messages why the NeXT stopped: see `menu_message.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/menu_message.hpp"

#include "core/input/usages.h"
#include "interface/f12/menu_layout.hpp"

namespace prvsly::f12 {

Message MessageFor(prvsly_stop stop, std::string_view why) {
  Message message{.stop = stop, .panel = WordsOf(MessageLayout(stop))};
  // A message's acting button is the way on, which Return presses.
  message.panel.returns = true;
  switch (stop) {
    case PRVSLY_STOP_SWITCHED_OFF:
      message.safe = Reply::PowerOff;
      message.acting = Reply::SwitchOn;
      break;
    case PRVSLY_STOP_HALTED:
      message.safe = Reply::MachinePanel;
      message.acting = Reply::SwitchOn;
      break;
    default:
      message.panel.text = why;
      message.safe = Reply::PowerOff;
      message.acting = Reply::RestartPreviously;
      break;
  }
  return message;
}

Reply MessageInput::Key(unsigned usage) {
  switch (usage) {
    case PRVSLY_USAGE_TAB:
    case PRVSLY_USAGE_LEFT:
    case PRVSLY_USAGE_RIGHT:
      m_bActingFocused = !m_bActingFocused;
      return Reply::Moved;
    case PRVSLY_USAGE_RETURN:
    case PRVSLY_USAGE_KEYPAD_ENTER:
      return m_pMessage->acting;
    case PRVSLY_USAGE_SPACE:
      return m_bActingFocused ? m_pMessage->acting : m_pMessage->safe;
    case PRVSLY_USAGE_F12:
      return Reply::Menu;
    default:
      return Reply::None;
  }
}

Reply MessageInput::Click(nextstep::Point tip) const {
  const QuestionButtons buttons = QuestionButtonsOf(MessageLayout(m_pMessage->stop), m_pMessage->panel);
  if (Contains(buttons.safe, tip)) {
    return m_pMessage->safe;
  }
  if (Contains(buttons.acting, tip)) {
    return m_pMessage->acting;
  }
  return Reply::None;
}

}  // namespace prvsly::f12
