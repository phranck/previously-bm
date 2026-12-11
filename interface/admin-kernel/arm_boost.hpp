/**
 * @file arm_boost.hpp
 * @brief Which boards run their CPU at 1800 MHz with `arm_boost`, and `config.txt`'s `arm_boost` line, read and turned in place.
 *
 * The Raspberry Pi documentation (`config_txt/common.adoc`, section
 * `arm_boost`) says the setting "applies only to later Raspberry Pi 4B
 * revisions, which include two-phase power delivery, and all revisions of
 * Raspberry Pi 400", that it raises the turbo clock from 1.5 GHz to 1.8 GHz,
 * and that `arm_boost=0` turns it off. Its revision code table
 * (`raspberry-pi/revision-codes.adoc`) lists those Pi 4 B boards as revisions
 * 1.4 and 1.5. The firmware reads `config.txt` before the kernel starts, so a
 * change takes effect at the next start.
 *
 * `card/config.txt` holds the line as `kArmBoostLineOn` in its `[pi4]`
 * section. `kArmBoostLineOff` is as long, so one is written over the other in
 * place, the way `PrefixLineEdit()` in `kernel_place.hpp` turns the prefix
 * line, and the file keeps its length.
 *
 * `ArmBoostSwitch` reads and turns the line on a card through `ConfigFiles`,
 * as `PrefixSwitch` does the prefix line, so the Pi's Control Board
 * (`prvsly_arm_boost()` in `host/system.h`) and the host tests run the same
 * switch. `arm_boost_test.cpp` covers everything here on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_KERNEL_ARM_BOOST_HPP_
#define PRVSLY_INTERFACE_ADMIN_KERNEL_ARM_BOOST_HPP_

#include "interface/admin-kernel/kernel_place.hpp"
#include "interface/admin-kernel/prefix_switch.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace prvsly::admin {

/// The boost line turned on: `"arm_boost=1"`, as `card/config.txt` ships it, so a board that can boost runs at 1800 MHz.
inline constexpr std::string_view kArmBoostLineOn = "arm_boost=1";

/// The boost line turned off: `"arm_boost=0"`, exactly as long as `kArmBoostLineOn`, so a board that can boost keeps 1500 MHz.
inline constexpr std::string_view kArmBoostLineOff = "arm_boost=0";

/// The section of `config.txt` the Pi 4 B and the Pi 400 read, in which the boost line counts: `"[pi4]"`.
inline constexpr std::string_view kArmBoostSection = "[pi4]";

/// The bit of a revision code that marks the new style, whose fields the rest of the code holds: bit 23.
inline constexpr std::uint32_t kRevisionNewStyleBit = 1U << 23U;

/// Where a revision code holds the board type: from bit 4 on.
inline constexpr unsigned kRevisionTypeShift = 4;

/// The board type's bits after `kRevisionTypeShift`: 8 bits, `0xff`.
inline constexpr std::uint32_t kRevisionTypeMask = 0xffU;

/// The board revision's bits, from bit 0 on: 4 bits, `0xf`, where `1` stands for revision 1.1, `4` for 1.4.
inline constexpr std::uint32_t kRevisionBoardMask = 0xfU;

/// The board type of a Raspberry Pi 4 Model B: `0x11`.
inline constexpr std::uint32_t kRevisionTypePi4B = 0x11U;

/// The board type of a Raspberry Pi 400: `0x13`.
inline constexpr std::uint32_t kRevisionTypePi400 = 0x13U;

/// The first Pi 4 B revision with the second power supply `arm_boost` needs: `4`, revision 1.4.
inline constexpr std::uint32_t kFirstBoostingPi4BRevision = 4;

/**
 * @brief Whether a board runs its CPU at 1800 MHz with `arm_boost=1`.
 * @param revision The board's revision code, as the firmware gives it (`CMachineInfo::GetRevisionRaw()`).
 * @return `true` for a Pi 400 of any revision and a Pi 4 B of revision 1.4 or later; `false` for every other board, an older Pi 4 B, and a code of the old style.
 */
[[nodiscard]] constexpr bool BoardCanBoost(std::uint32_t revision) {
  if ((revision & kRevisionNewStyleBit) == 0) {
    return false;
  }
  const std::uint32_t type = (revision >> kRevisionTypeShift) & kRevisionTypeMask;
  return type == kRevisionTypePi400 || (type == kRevisionTypePi4B && (revision & kRevisionBoardMask) >= kFirstBoostingPi4BRevision);
}

/**
 * @brief What `config.txt`'s boost line says.
 *
 * Only `kArmBoostLineOn` or `kArmBoostLineOff` on a line of its own in the
 * `kArmBoostSection` section counts, and of two the later one, as the
 * firmware reads the file in order. A section starts at a line that begins
 * with `[`.
 *
 * @param config The file's text.
 * @return `true` for `kArmBoostLineOn`, `false` for `kArmBoostLineOff`; `std::nullopt` if the section holds neither.
 */
[[nodiscard]] std::optional<bool> ArmBoostOf(std::string_view config);

/**
 * @brief The edit that turns `config.txt`'s boost line on or off.
 * @param config The file's text.
 * @param on `true` to turn it on, `false` to turn it off.
 * @return The place of the boost line that counts (`ArmBoostOf()`), and the form asked for; `std::nullopt` if the section has no boost line, if it already reads the form asked for, or if it lies across two sectors of the card (`EditInOneSector()`).
 */
[[nodiscard]] std::optional<ConfigEdit> ArmBoostLineEdit(std::string_view config, bool on);

/** @brief `config.txt`'s boost line on a card, read and turned in place. */
class ArmBoostSwitch {
public:
  /**
   * @brief A switch over a card.
   * @param files The card; it outlives the switch.
   */
  explicit ArmBoostSwitch(ConfigFiles &files) : m_pFiles(&files) {}
  ArmBoostSwitch(const ArmBoostSwitch &) = delete;
  ArmBoostSwitch &operator=(const ArmBoostSwitch &) = delete;
  ArmBoostSwitch(ArmBoostSwitch &&) = delete;
  ArmBoostSwitch &operator=(ArmBoostSwitch &&) = delete;
  ~ArmBoostSwitch() = default;

  /**
   * @brief What the card's `config.txt` says of the boost now.
   * @return `ArmBoostOf()` for the file at `kConfigPath`; `std::nullopt` also if it cannot be read whole.
   */
  [[nodiscard]] std::optional<bool> State();

  /**
   * @brief Turns the card's boost line on or off in place.
   * @param on `true` for `kArmBoostLineOn`, `false` for `kArmBoostLineOff`.
   * @return `true` once the line reads the form asked for, also if it did before; `false` if `config.txt` cannot be read, has no boost line, the line lies across two sectors, or the card refused.
   */
  [[nodiscard]] bool Turn(bool on);

private:
  ConfigFiles *m_pFiles;                      ///< The card, from the constructor.
  std::array<char, kConfigBytesMax> m_Read{};  ///< Where `config.txt` is read to; all `0` at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_KERNEL_ARM_BOOST_HPP_
