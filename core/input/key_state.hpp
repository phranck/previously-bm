/**
 * @file key_state.hpp
 * @brief The keys held across all USB keyboards, and their changes.
 *
 * Each keyboard reports its own modifier byte and up to six keys (the boot
 * protocol's report). The emulator sees the union of all of them: a key is
 * down while any keyboard holds it, and a change of the union is one key
 * event. A report saying too many keys are down (ErrorRollOver) carries no
 * key information and is ignored.
 *
 * Pure, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_INPUT_KEY_STATE_HPP_
#define PRVSLY_CORE_INPUT_KEY_STATE_HPP_

#include "core/input/held_keys.hpp"

#include <array>
#include <cstdint>

namespace input {

/// The USB keyboards followed: `4`. The Pi's kernel keeps that many places
/// and looks for Circle's `ukbd1` to `ukbd4` (`Keyboards::Attach` in
/// `boards/raspberry-pi/input/keyboards.cpp`), so a fifth keyboard is not
/// read. `KeyState` keeps the last report of each.
constexpr unsigned kMaxKeyboards = 4;
/// The keys a boot protocol report holds: `6`. Circle hands each report
/// over as that many usages (`Keyboards::ReportHandler`).
constexpr unsigned kReportKeys = 6;
/// ErrorRollOver: `0x01`, in place of the keys when more keys are down than
/// a report holds. `KeyState::Report()` ignores a report holding it, so the
/// keys held stay as they were.
constexpr std::uint8_t kRolloverError = 0x01;

/**
 * @brief One keyboard's report.
 *
 * A default report holds no key, so `KeyState::Remove()` and a removed
 * keyboard (`Keyboards::RemovedHandler`) release everything with one.
 */
struct KeyReport {
  /// Its modifier byte, from `0x00` to `0xFF`, one bit a modifier as
  /// `core/input/usages.h` names them; `0`, none held, by default.
  std::uint8_t modifiers = 0;
  /// The keys down, by usage: `0` for none, `1` to `3` a keyboard's error
  /// codes, and `4` to `255` keys. All `0` by default.
  std::array<std::uint8_t, kReportKeys> keys{};
};

/**
 * @brief The union of what the keyboards hold.
 *
 * The Pi's USB keyboards keep one, written on core 0 by the USB interrupt
 * (`Keyboards` in `boards/raspberry-pi/input/keyboards.hpp`).
 */
class KeyState {
public:
  /**
   * @brief Takes a keyboard's report and gives each key that changed.
   * @param keyboard The keyboard, `0` to `kMaxKeyboards - 1`; any other
   *        number is ignored.
   * @param report Its report; a rollover report is ignored.
   * @param changed Called as `changed(KeyChange)` for each key of the union
   *        that went down or up, in order of usage. The Pi's keyboards queue
   *        each change for the emulator, where a full queue drops a press but
   *        never the release of a key it passed on pressed
   *        (`Keyboards::Take`, `KeyChangeQueue`).
   */
  template <typename Changed>
  void Report(unsigned keyboard, const KeyReport &report, Changed changed) {
    if (keyboard >= kMaxKeyboards || IsRollover(report)) {
      return;
    }
    m_Reports.at(keyboard) = report;
    const std::array<bool, kUsageCount> down = Union();
    for (unsigned usage = kFirstKeyUsage; usage < kUsageCount; usage++) {
      if (down.at(usage) != m_Held.Down(usage)) {
        const KeyChange change{.usage = static_cast<std::uint8_t>(usage), .pressed = down.at(usage)};
        m_Held.Apply(change);
        changed(change);
      }
    }
  }

  /**
   * @brief A keyboard is gone: everything it held is released.
   * @param keyboard The keyboard, as for `Report()`.
   * @param changed As for `Report()`.
   */
  template <typename Changed>
  void Remove(unsigned keyboard, Changed changed) {
    Report(keyboard, KeyReport{}, changed);
  }

  /**
   * @brief The keys held, for the emulator's core.
   * @return The union, which the Pi's keyboards answer
   *         `prvsly_key_down` and `prvsly_key_modifiers` from
   *         (`Keyboards::Down`, `Keyboards::Modifiers`).
   */
  [[nodiscard]] const HeldKeys &Held() const { return m_Held; }

private:
  /**
   * @brief Whether a report carries no key information.
   * @param report Any report.
   * @return `true` if one of its keys is `kRolloverError`, `false`
   *         otherwise.
   */
  static bool IsRollover(const KeyReport &report);

  /**
   * @brief Which keys any keyboard holds.
   * @return One flag a usage, `true` if a keyboard holds it, the modifiers'
   *         included; `false` for usages `0` to `3`.
   */
  [[nodiscard]] std::array<bool, kUsageCount> Union() const;

  /// Each keyboard's last report; all empty at the start.
  std::array<KeyReport, kMaxKeyboards> m_Reports{};
  /// Their union, written by `Report()` only; nothing held at the start.
  HeldKeys m_Held;
};

}  // namespace input

#endif  // PRVSLY_CORE_INPUT_KEY_STATE_HPP_
