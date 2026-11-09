//
// keyboardbehaviour.h
//
// Stands in for Circle's `CKeyboardBehaviour` in the keyboard test. The USB
// keyboard driver tells it each key that goes down or up
// (`CUSBKeyboardDevice::ReportHandler()`); the stand-in records them in that
// order, for all keyboards together, so the test reads what the driver
// reported without reaching into the driver's private behaviour.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_PATCHES_USB_STUBS_KEYBOARDBEHAVIOUR_H_
#define PRVSLY_PATCHES_USB_STUBS_KEYBOARDBEHAVIOUR_H_

#include <circle/types.h>

#include <vector>

/// @name The LED bits of the behaviour, as Circle's `keyboardbehaviour.h` defines them
/// @{
#define KEYB_LED_NUM_LOCK (1 << 0)     ///< Num Lock.
#define KEYB_LED_CAPS_LOCK (1 << 1)    ///< Caps Lock.
#define KEYB_LED_SCROLL_LOCK (1 << 2)  ///< Scroll Lock.
/// @}

typedef void TKeyPressedHandler(const char *pString);  ///< Takes the text of a key, as in Circle.
typedef void TSelectConsoleHandler(unsigned nConsole);  ///< Selects a console, as in Circle.
typedef void TShutdownHandler(void);                    ///< Shuts down, as in Circle.

/// @brief A key the driver reported going down or up.
struct TKeyEvent {
  bool pressed = false;  ///< `true` for down, `false` for up; `false` by default.
  u8 code = 0;           ///< The key code, a usage or `0x80` plus a modifier bit; `0` by default.

  /// @brief Whether two events are the same.
  bool operator==(const TKeyEvent &other) const = default;
};

/// @brief Circle's keyboard behaviour, recording each key that goes down or up.
class CKeyboardBehaviour {
 public:
  /// @brief Records a key going down.
  /// @param ucKeyCode The key code.
  void KeyPressed(u8 ucKeyCode) { s_Events.push_back({true, ucKeyCode}); }

  /// @brief Records a key going up.
  /// @param ucKeyCode The key code.
  void KeyReleased(u8 ucKeyCode) { s_Events.push_back({false, ucKeyCode}); }

  /// @brief Ignores a handler; the test reads the record instead.
  void RegisterKeyPressedHandler([[maybe_unused]] TKeyPressedHandler *handler) {}

  /// @brief Ignores a handler; the test reads the record instead.
  void RegisterSelectConsoleHandler([[maybe_unused]] TSelectConsoleHandler *handler) {}

  /// @brief Ignores a handler; the test reads the record instead.
  void RegisterShutdownHandler([[maybe_unused]] TShutdownHandler *handler) {}

  /// @brief The LED status.
  /// @return `0`, all off.
  u8 GetLEDStatus() const { return 0; }

  /// @brief Takes the keys recorded so far.
  /// @return The events in the order the driver reported them; the record is empty afterwards.
  static std::vector<TKeyEvent> TakeEvents() {
    std::vector<TKeyEvent> events;
    events.swap(s_Events);
    return events;
  }

 private:
  static inline std::vector<TKeyEvent> s_Events;  ///< The keys reported and not yet taken; none at the start.
};

#endif  // PRVSLY_PATCHES_USB_STUBS_KEYBOARDBEHAVIOUR_H_
