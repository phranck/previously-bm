/**
 * @file keyboards.hpp
 * @brief The USB keyboards, as one keyboard for the emulator.
 *
 * Circle calls the report handler from the USB interrupt on core 0, which
 * merges the keyboards' reports (`KeyState`) and queues each change; the
 * emulator on core 1 takes the changes from the queue and asks which keys
 * are held, both atomic (`KeyChangeQueue`, `HeldKeys`). Keyboards come and
 * go at task level on core 0; a keyboard that goes releases its keys with
 * the USB interrupt masked, so the queue keeps a single writer.
 *
 * Source: Circle, `include/circle/usb/usbkeyboard.h` (the raw report
 * handler, its modifier byte and six keys).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_INPUT_KEYBOARDS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_INPUT_KEYBOARDS_HPP_

#include "core/input/key_change_queue.hpp"
#include "core/input/key_state.hpp"

#include "boards/raspberry-pi/circle/headers.hpp"

#include <circle/devicenameservice.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace input {

/// The places of the queue of key changes for the emulator: `128`, so it
/// holds `127` changes (`KeyChangeQueue`). Each time the emulator looks it
/// takes as many changes as its own queue has a place for
/// (`prvsly_key_event()`, `prvsly::KeyQueue::Fill`), and the rest wait
/// here. While it doesn't look, or its queue is full, this queue fills, and
/// a press finding no place beyond those kept for the releases of the keys
/// passed on pressed is dropped, though `Down()` and `Modifiers()` still
/// see it. Such a release always finds its place, so a key let go, or held
/// as its keyboard goes, never stays down.
constexpr std::size_t kKeyQueuePlaces = 128;

/**
 * @brief The USB keyboards plugged in, up to `kMaxKeyboards`, `4`, at once.
 *
 * The kernel holds one (`Kernel::GetKeyboards()` in
 * `boards/raspberry-pi/kernel/pi_kernel.hpp`), which `prvsly_key_event()`,
 * `prvsly_key_down()` and `prvsly_key_modifiers()` read on core 1
 * (`boards/raspberry-pi/kernel/host_entry.cpp`). A test build joins the web
 * UI's keys to them there.
 */
class Keyboards {
public:
  /** @brief Sets up the four places, empty. */
  Keyboards();
  Keyboards(const Keyboards &) = delete;
  Keyboards &operator=(const Keyboards &) = delete;
  Keyboards(Keyboards &&) = delete;
  Keyboards &operator=(Keyboards &&) = delete;
  ~Keyboards() = default;

  /**
   * @brief Takes the keyboards plugged in since the last call; core 0, task
   *        level.
   *
   * The kernel calls it as it launches the emulator, and again each time
   * USB's plug and play finds a change (`Kernel::Run`). Each empty place
   * looks for Circle's keyboard of its number, `"ukbd1"` to `"ukbd4"`, and
   * one found is logged as `"Keyboard "` and its number and `" connected"`.
   * A fifth keyboard is not taken.
   *
   * @param names Circle's device names, where USB keyboards appear.
   */
  void Attach(CDeviceNameService &names);

  /**
   * @brief The next key change for the emulator; core 1.
   * @return The oldest change queued, or `std::nullopt` while there is none,
   *         and a test build then asks the web UI.
   */
  [[nodiscard]] std::optional<KeyChange> Next();

  /**
   * @brief Whether any keyboard holds a key; any core.
   *
   * The menu's key repeat asks it through `prvsly_key_down()`.
   *
   * @param usage The key's USB HID usage, any; outside `0` to `255` none is
   *        held.
   * @return `true` if held, `false` if not.
   */
  [[nodiscard]] bool Down(unsigned usage) const;

  /**
   * @brief The modifier keys any keyboard holds; any core.
   *
   * The menu reads Shift and Control from it through
   * `prvsly_key_modifiers()`.
   *
   * @return One bit a modifier, left control in bit `0`, as
   *         `core/input/usages.h` names them, from `0x00` to `0xFF`.
   */
  [[nodiscard]] std::uint8_t Modifiers() const;

private:
  /** @brief A keyboard's place, which its handlers get as their context. */
  struct Slot {
    /// The keyboards it belongs to; `nullptr` by default, and the constructor
    /// sets it.
    Keyboards *owner = nullptr;
    /// Its number, from `0` to `kMaxKeyboards - 1`, `3`; Circle's name for
    /// its keyboard has it plus one. `KeyState` keeps that keyboard's keys
    /// under it. `0` by default.
    unsigned index = 0;
    /// The keyboard there, or `nullptr`, the default, while there is none;
    /// core 0 at task level only.
    CUSBKeyboardDevice *device = nullptr;
  };

  /**
   * @brief A keyboard's report; the USB interrupt on core 0.
   * @param modifiers Its modifier byte, `0x00` to `0xFF`, one bit a
   *        modifier held.
   * @param keys The keys down, `kReportKeys`, `6`, of them, by usage; `0` for
   *        none.
   * @param context Its `Slot`.
   */
  static void ReportHandler(unsigned char modifiers,
                            const unsigned char keys[kReportKeys],  // NOLINT(cppcoreguidelines-avoid-c-arrays): Circle's TKeyStatusHandlerRawEx
                            void *context);

  /**
   * @brief A keyboard is gone; core 0.
   *
   * Every key it held is released, as an empty report from it would, and
   * its place is empty for the next `Attach()`.
   *
   * @param device The keyboard, left aside.
   * @param context Its `Slot`.
   */
  static void RemovedHandler(CDevice *device, void *context);

  /**
   * @brief Queues the changes a report makes; core 0.
   *
   * A key the other keyboards still hold doesn't change, so only the
   * keyboards' union reaches the emulator (`KeyState::Report()`). A full
   * queue drops a press, never the release of a key it passed on pressed
   * (`KeyChangeQueue::Push()`).
   *
   * @param keyboard The keyboard's number, `0` to `3`.
   * @param report Its report.
   */
  void Take(unsigned keyboard, const KeyReport &report);

  /// The keyboards' places, `kMaxKeyboards` of them; each empty at the start.
  std::array<Slot, kMaxKeyboards> m_Slots;
  /// What they hold; none at the start. Written on core 0 only.
  KeyState m_State;
  /// Their changes, from core 0 to core 1; empty at the start.
  KeyChangeQueue<kKeyQueuePlaces> m_Queue;
};

}  // namespace input

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_INPUT_KEYBOARDS_HPP_
