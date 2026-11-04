/**
 * @file menu_message.hpp
 * @brief The messages why the NeXT stopped, as the F12 menu's attention
 *        panels: what each says and offers, and what keys and clicks answer.
 *
 * The NeXT switched itself off, its CPU halted, or Previous can't go on
 * (`prvsly_stop` in `emulator/previous/machine/front_calls.h`). Each message
 * stands on the desk alone, the menu hidden, as phranck approved on
 * November 1, 2026 (`docs/f12-mockup/desk.html`): its name, two paragraphs,
 * and two buttons, the acting one at the right taking Return. Tab and the
 * arrow keys move the keyboard's ring between them, which starts on the safe
 * one at the left, Space presses the one it is on, and F12 opens the menu.
 * Escape answers nothing, as neither button is a Cancel.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_MENU_MESSAGE_HPP_
#define PRVSLY_INTERFACE_F12_MENU_MESSAGE_HPP_

#include "emulator/previous/machine/front_calls.h"
#include "interface/f12/menu_picture.hpp"
#include "interface/f12/menu_structure.hpp"
#include "interface/nextstep/canvas.hpp"

#include <cstdint>
#include <string_view>

namespace prvsly::f12 {

/** @brief What a key or a click in a message asks for. */
enum class Reply : std::uint8_t {
  None,               ///< Nothing: a key with no meaning, or a click beside the buttons. The default.
  Moved,              ///< The keyboard's ring moved to the other button: draw again.
  SwitchOn,           ///< Switch NeXT On, or Restart NeXT after the CPU halted: the NeXT starts again.
  PowerOff,           ///< Power Off Previously: Previously shuts down, and then the power can be switched off.
  RestartPreviously,  ///< Restart Previously, after Previous stopped: Previously starts again.
  /// Previously Menu...: the menu opens on the Machine panel, and the NeXT
  /// starts again once it closes.
  MachinePanel,
  /// F12: the menu opens; once it closes the NeXT starts again, or after
  /// Previous stopped the message shows again.
  Menu,
};

/** @brief A message: why, its attention panel, and what each button answers. */
struct Message {
  /// Why the NeXT stopped, which says where its parts stand
  /// (`MessageLayout()`); switched off by default.
  prvsly_stop stop = PRVSLY_STOP_SWITCHED_OFF;
  Question panel{};            ///< What it says, and its buttons' words; nothing by default.
  Reply safe = Reply::None;    ///< What the safe button, at the left, answers; nothing by default.
  Reply acting = Reply::None;  ///< What the acting button, at the right, answers; nothing by default.
};

/**
 * @brief The message why the NeXT stopped, its words the mockup's as
 *        measured (`MessageLayout()` in `menu_layout.hpp`).
 * @param stop Why. `PRVSLY_STOP_SWITCHED_OFF` gives Switched Off with Power
 *        Off Previously and Switch NeXT On; `PRVSLY_STOP_HALTED` CPU Halted
 *        with Previously Menu... and Restart NeXT; `PRVSLY_STOP_PREVIOUS` and
 *        any other value Previous Stopped with Power Off Previously and
 *        Restart Previously.
 * @param why With `PRVSLY_STOP_PREVIOUS`, the reason, which stands as the
 *        first paragraph in place of the mockup's sample and has to outlive
 *        the message; left out otherwise.
 * @return The message, every acting button taking Return.
 */
Message MessageFor(prvsly_stop stop, std::string_view why);

/** @brief The keyboard's ring in a message, and what keys and clicks answer. */
class MessageInput {
public:
  /**
   * @brief The input of a message that outlives it, the ring on its safe
   *        button.
   * @param message The message.
   */
  explicit MessageInput(const Message &message) noexcept : m_pMessage(&message) {}

  /**
   * @brief Takes one key press.
   * @param usage The key's USB HID usage (`core/input/usages.h`).
   * @return `Moved` for Tab and the left and right arrows, which move the
   *         ring; the acting button's answer for Return and the keypad's
   *         Enter; the answer of the button the ring is on for Space;
   *         `Reply::Menu` for F12; nothing for any other key.
   */
  Reply Key(unsigned usage);

  /**
   * @brief Takes one click.
   * @param tip The pixel the pointer's tip is on.
   * @return The answer of the button it lands on (`QuestionButtonsOf()`);
   *         nothing beside them. The ring stays where it is.
   */
  [[nodiscard]] Reply Click(nextstep::Point tip) const;

  /**
   * @brief Whether the ring is on the acting button.
   * @return `true` once Tab or an arrow moved it there; `false` while the
   *         safe button has it, which it has first.
   */
  [[nodiscard]] bool ActingFocused() const { return m_bActingFocused; }

private:
  const Message *m_pMessage;      ///< The message, never null.
  bool m_bActingFocused = false;  ///< The ring on the acting button; on the safe one at the start.
};

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_MENU_MESSAGE_HPP_
