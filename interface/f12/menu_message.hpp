/**
 * @file menu_message.hpp
 * @brief The F12 menu's messages as attention panels: why the NeXT stopped,
 *        and that no drive holds the disk it is to start from; what each says
 *        and offers, and what keys and clicks answer.
 *
 * The NeXT switched itself off, its CPU halted, or Previous can't go on
 * (`prvsly_stop` in `emulator/previous/machine/front_calls.h`); or, before it
 * starts, no drive holds the disk it is set to start from
 * (`prvsly_start_disk`). Each message stands on the desk alone, the menu
 * hidden, as phranck approved on November 1, 2026
 * (`docs/f12-mockup/desk.html`): its name, two paragraphs, and two buttons,
 * the acting one at the right taking Return. Tab and the arrow keys move the
 * keyboard's ring between them, which starts on the button at the left,
 * Space presses the one it is on, and F12 opens the menu. Escape answers
 * nothing, as neither button is a Cancel.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_MENU_MESSAGE_HPP_
#define PRVSLY_INTERFACE_F12_MENU_MESSAGE_HPP_

#include "emulator/previous/machine/front_calls.h"
#include "interface/f12/menu_area.hpp"
#include "interface/f12/menu_layout.hpp"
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
  /// Switch NeXT On, Restart NeXT after the CPU halted, or Start NeXT before
  /// it starts without its disk: the NeXT starts as it is set.
  SwitchOn,
  PowerOff,           ///< Power Off Previously: Previously shuts down, and then the power can be switched off.
  RestartPreviously,  ///< Restart Previously, after Previous stopped: Previously starts again.
  /// Previously Menu... after the CPU halted: the menu opens on the Machine
  /// panel, and the NeXT starts again once it closes.
  MachinePanel,
  /// Previously Menu... before the NeXT starts without its disk: the menu
  /// opens on the Disks panel, and once it closes the disk is looked for
  /// again.
  DisksPanel,
  /// F12: the menu opens; once it closes the message ends, or after Previous
  /// stopped shows again (`Message::again_after_menu`).
  Menu,
};

/** @brief A message: its attention panel, and what each button answers. */
struct Message {
  /// Where its parts stand (`MessageLayout()`, `NoStartDiskLayout()`); no
  /// parts by default, which draws nothing and has no buttons.
  PanelLayout layout{};
  Question panel{};            ///< What it says, and its buttons' words; nothing by default.
  Reply safe = Reply::None;    ///< What the button at the left answers; nothing by default.
  Reply acting = Reply::None;  ///< What the acting button, at the right, answers; nothing by default.
  /// Whether the message shows again once a menu it opened closes, as after
  /// Previous stopped, where there is no NeXT to start; `false` by default,
  /// and the message then ends with the menu.
  bool again_after_menu = false;
};

/**
 * @brief The message why the NeXT stopped, its words the mockup's as
 *        measured (`MessageLayout()` in `menu_layout.hpp`).
 * @param stop Why. `PRVSLY_STOP_SWITCHED_OFF` gives Switched Off with Power
 *        Off Previously and Switch NeXT On; `PRVSLY_STOP_HALTED` CPU Halted
 *        with Previously Menu... and Restart NeXT; `PRVSLY_STOP_PREVIOUS` and
 *        any other value Previous Stopped with Power Off Previously and
 *        Restart Previously, which shows again after the menu.
 * @param why With `PRVSLY_STOP_PREVIOUS`, the reason, which stands as the
 *        first paragraph in place of the mockup's sample and has to outlive
 *        the message; left out otherwise.
 * @return The message, every acting button taking Return.
 */
Message MessageFor(prvsly_stop stop, std::string_view why);

/**
 * @brief The message before the NeXT starts from a disk no drive holds, its
 *        words the mockup's as measured (`NoStartDiskLayout()`).
 * @param disk The disk, which its first paragraph names with its drives.
 * @return No Start Disk, with Start NeXT at the left and Previously Menu...,
 *         which opens the Disks panel and takes Return, at the right.
 */
Message NoStartDiskMessage(prvsly_start_disk disk);

/** @brief The keyboard's ring in a message, and what keys and clicks answer. */
class MessageInput {
public:
  /**
   * @brief The input of a message that outlives it, the ring on the button
   *        at the left.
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
   * @param area The picture's size, from `MenuArea()`; the message stands in
   *        it moved by `AttentionOffset()`, as `DrawMessagePicture()` draws it.
   * @param tip The pixel the pointer's tip is on, in the picture.
   * @return The answer of the button it lands on (`QuestionButtonsOf()`);
   *         nothing beside them. The ring stays where it is.
   */
  [[nodiscard]] Reply Click(MenuSize area, nextstep::Point tip) const;

  /**
   * @brief Whether the ring is on the acting button.
   * @return `true` once Tab or an arrow moved it there; `false` while the
   *         button at the left has it, which it has first.
   */
  [[nodiscard]] bool ActingFocused() const { return m_bActingFocused; }

private:
  const Message *m_pMessage;      ///< The message, never null.
  bool m_bActingFocused = false;  ///< The ring on the acting button; on the one at the left at the start.
};

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_MENU_MESSAGE_HPP_
