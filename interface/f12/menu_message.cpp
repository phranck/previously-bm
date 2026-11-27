/**
 * @file menu_message.cpp
 * @brief The F12 menu's messages: see `menu_message.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/menu_message.hpp"

#include "core/input/usages.h"

namespace prvsly::f12 {

namespace {

/**
 * @brief A message laid out as the mockup has it, with its words.
 * @param layout Where its parts stand, and its words.
 * @return The message, its acting button taking Return, as it is the way on;
 *         its buttons answer nothing yet.
 */
Message MessageOf(const PanelLayout &layout) {
  Message message{.layout = layout, .panel = WordsOf(layout)};
  message.panel.returns = true;
  return message;
}

}  // namespace

Message MessageFor(prvsly_stop stop, std::string_view why) {
  Message message = MessageOf(MessageLayout(stop));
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
      message.again_after_menu = true;
      break;
  }
  return message;
}

Message NoStartDiskMessage(prvsly_start_disk disk) {
  Message message = MessageOf(NoStartDiskLayout(disk));
  message.safe = Reply::SwitchOn;
  message.acting = Reply::DisksPanel;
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

Reply MessageInput::Click(MenuSize area, nextstep::Point tip) const {
  const QuestionButtons buttons = QuestionButtonsOf(m_pMessage->layout, m_pMessage->panel);
  const nextstep::Point offset = AttentionOffset(area);
  const nextstep::Point in_mockup{.column = tip.column - offset.column, .row = tip.row - offset.row};
  if (Contains(buttons.safe, in_mockup)) {
    return m_pMessage->safe;
  }
  if (Contains(buttons.acting, in_mockup)) {
    return m_pMessage->acting;
  }
  return Reply::None;
}

}  // namespace prvsly::f12
