/**
 * @file menu_values.hpp
 * @brief What every control of the Control Board shows now.
 *
 * One row a `Setting` (`menu_structure.hpp`): the choice of a radio group, a
 * slider, a shelf, a list or a pop-up list; whether a switch is on; an
 * entry's text; how many rows a list filled at run time has. Beside them,
 * where each panel was left after its title bar was dragged. The menu's
 * input changes them as keys come (`menu_input.hpp`), and the menu's panels
 * in the kernel (P068) fill them from where each value lives and write the
 * changes back.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_MENU_VALUES_HPP_
#define PRVSLY_INTERFACE_F12_MENU_VALUES_HPP_

#include "interface/f12/menu_structure.hpp"
#include "interface/nextstep/canvas.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace prvsly::f12 {

/// The choice of a control none of whose options is chosen, as the CPU clock
/// slider for a clock that is none of its steps (`MenuValues::ClearChoice()`):
/// `-1`. A slider draws its knob at the start and no figure beside it, and the
/// arrows and a click choose a step from it.
inline constexpr int kNoChoice = -1;

/** @brief Every control's present value, by `Setting`. */
class MenuValues {
public:
  /**
   * @brief A choice: the option chosen of a radio group, a slider, a shelf,
   *        a list or a pop-up list.
   * @param setting The value, any.
   * @return The option's index, from `0`; `0` until set; `kNoChoice` after
   *         `ClearChoice()` until a choice is set.
   */
  [[nodiscard]] int Choice(Setting setting) const;

  /**
   * @brief Sets a choice.
   * @param setting The value, any.
   * @param choice The option's index; one below `0` counts as `0`. The
   *        menu's input keeps it below the control's options or rows.
   */
  void SetChoice(Setting setting, int choice);

  /**
   * @brief Chooses none of a control's options: its choice is `kNoChoice`
   *        until one is set.
   * @param setting The value, any.
   */
  void ClearChoice(Setting setting);

  /**
   * @brief Whether a switch is on.
   * @param setting The value, any.
   * @return `true` if on; `false` until set.
   */
  [[nodiscard]] bool On(Setting setting) const;

  /**
   * @brief Turns a switch on or off.
   * @param setting The value, any.
   * @param on `true` for on.
   */
  void SetOn(Setting setting, bool on);

  /**
   * @brief An entry's text.
   * @param setting The value, any.
   * @return Its UTF-8 text, up to `kTextMax` bytes; empty until set.
   */
  [[nodiscard]] std::string_view Text(Setting setting) const;

  /**
   * @brief Sets an entry's text.
   * @param setting The value, any.
   * @param text The UTF-8 text, any.
   * @return `true` once it is set; `false` for one longer than `kTextMax`
   *         bytes, which leaves the text as it was.
   */
  bool SetText(Setting setting, std::string_view text);

  /**
   * @brief Overwrites every byte an entry's text can hold with zeroes and
   *        makes it empty, so a password typed into it is not left in
   *        memory (`ClearTextSecurely()`).
   * @param setting The value, any.
   */
  void ClearText(Setting setting);

  /**
   * @brief Types a character at the end of an entry's text.
   * @param entry The entry: its value (`Control::setting`), the most bytes
   *        its text takes (`Control::length_max`), of which more than
   *        `kTextMax` takes `kTextMax`, and the most code points it takes
   *        (`Control::code_points_max`), `0` for no count.
   * @param code_point The character, a Unicode code point from `0x20`, below
   *        `0x110000` and not a surrogate.
   * @return `true` once it is added as UTF-8; `false` for a control
   *         character, an invalid code point, no room left in the entry's
   *         bytes for all of the character, or an entry that holds its most
   *         code points already, which leave the text as it was.
   */
  bool Type(const Control &entry, char32_t code_point);

  /**
   * @brief Types a character at the end of a value's text, as `Type()` above
   *        does for an entry that takes `kTextMax` bytes.
   * @param setting The value, any.
   * @param code_point The character, as above.
   * @return As above.
   */
  bool Type(Setting setting, char32_t code_point) { return Type(Control{.setting = setting}, code_point); }

  /**
   * @brief Deletes the last character of an entry's text.
   * @param setting The value, any.
   * @return `true` once a character is gone; `false` for empty text.
   */
  bool Erase(Setting setting);

  /**
   * @brief How many rows a list filled at run time has, the Wi-Fi networks
   *        in reach; or how many of a control's own options it offers now,
   *        the first ones, as the memory a machine takes and the models a
   *        board comes in (`Offered()` in `menu_input.hpp`).
   * @param setting The value, any.
   * @return The rows, from `0`; `0` until set, which for a control with
   *         options of its own offers all of them.
   */
  [[nodiscard]] int Rows(Setting setting) const;

  /**
   * @brief Sets how many rows a list filled at run time has, or how many of
   *        a control's options it offers.
   * @param setting The value, any.
   * @param rows The rows; below `0` counts as `0`.
   */
  void SetRows(Setting setting, int rows);

  /**
   * @brief Whether the resolution setting applies, so the Display panel
   *        shows its radio buttons (`Shown::ResolutionChoice`).
   * @return `true` once set so; `false` at the start.
   */
  [[nodiscard]] bool ResolutionChoice() const { return m_bResolutionChoice; }

  /**
   * @brief Sets whether the resolution setting applies, from
   *        `prvsly_display_resolution_choice()`.
   * @param applies `true` where it does.
   */
  void SetResolutionChoice(bool applies) { m_bResolutionChoice = applies; }

  /**
   * @brief Whether the board can boost and `config.txt` has the line to turn,
   *        so the Machine panel shows its ARM switch (`Shown::ArmBoost`).
   * @return `true` once set so; `false` at the start.
   */
  [[nodiscard]] bool ArmBoostChoice() const { return m_bArmBoostChoice; }

  /**
   * @brief Sets whether the Machine panel shows its ARM switch, from
   *        `prvsly_arm_boost()`.
   * @param offered `true` where it answers other than `PRVSLY_ARM_BOOST_NONE`.
   */
  void SetArmBoostChoice(bool offered) { m_bArmBoostChoice = offered; }

  /**
   * @brief Whether the board has a fan connector, so the menu shows its
   *        Cooling entry (`Shown::FanConnector`).
   * @return `true` once set so; `false` at the start.
   */
  [[nodiscard]] bool FanChoice() const { return m_bFanChoice; }

  /**
   * @brief Sets whether the menu shows its Cooling entry, from
   *        `prvsly_fan_connector()`.
   * @param offered `true` where it answers other than `0`.
   */
  void SetFanChoice(bool offered) { m_bFanChoice = offered; }

  /**
   * @brief Whether the drive the Disks panel shows has a disk in it
   *        (`Enabled::DiskInDrive`).
   * @return `true` once set so; `false` at the start.
   */
  [[nodiscard]] bool DiskInDrive() const { return m_bDiskInDrive; }

  /**
   * @brief Sets whether the drive the Disks panel shows has a disk in it.
   * @param inserted `true` where it has.
   */
  void SetDiskInDrive(bool inserted) { m_bDiskInDrive = inserted; }

  /**
   * @brief The fixed offset an older time zone setting names, which the
   *        Network panel shows while none of its zones is chosen
   *        (`Choice(Setting::TimeZone)` is `kNoChoice`).
   * @return Minutes east of UTC; `0` at the start.
   */
  [[nodiscard]] int FixedZoneMinutes() const { return m_nFixedZoneMinutes; }

  /**
   * @brief Sets the fixed offset an older time zone setting names.
   * @param minutes_east Minutes east of UTC, as `ReadTimeZone()` reads them.
   */
  void SetFixedZoneMinutes(int minutes_east) { m_nFixedZoneMinutes = minutes_east; }

  /**
   * @brief Where a panel was left after its title bar was dragged
   *        (`panel_place.hpp`).
   * @param panel The panel, any.
   * @return Its frame's top left corner in the menu's picture; none until
   *         set, for a panel that stands where the layout puts it.
   */
  [[nodiscard]] std::optional<nextstep::Point> PanelPlace(PanelId panel) const;

  /**
   * @brief Sets where a panel was left, or forgets it.
   * @param panel The panel, any.
   * @param place Its frame's top left corner; none for the layout's place.
   */
  void SetPanelPlace(PanelId panel, std::optional<nextstep::Point> place);

private:
  /** @brief One value's row. */
  struct Slot {
    int choice = 0;                        ///< The option chosen, from `0`, or `kNoChoice`; `0` at the start.
    bool on = false;                       ///< A switch's state; off at the start.
    std::array<char, kTextMax> text{};     ///< An entry's UTF-8 text, `length` bytes of it; empty at the start.
    std::size_t length = 0;                ///< Its bytes, from `0` to `kTextMax`; `0` at the start.
    int rows = 0;                          ///< A list's rows filled at run time, from `0`; `0` at the start.
  };

  /**
   * @brief One value's row.
   * @param setting The value, any.
   * @return Its row.
   */
  [[nodiscard]] Slot &SlotOf(Setting setting);

  /**
   * @brief One value's row, for reading.
   * @param setting The value, any.
   * @return Its row.
   */
  [[nodiscard]] const Slot &SlotOf(Setting setting) const;

  std::array<Slot, kSettings> m_Slots{};  ///< Every value's row; all at their start.
  /// Whether each board on the shelf holds a NeXTdimension. The station's
  /// stays off; the two cubes' choices survive switching between them.
  std::array<bool, next::kModels.size()> m_Dimensions{};
  bool m_bResolutionChoice = false;       ///< Whether the resolution applies; `false` at the start.
  bool m_bArmBoostChoice = false;         ///< Whether the ARM switch is shown; `false` at the start.
  bool m_bFanChoice = false;              ///< Whether the Cooling entry is shown; `false` at the start.
  bool m_bDiskInDrive = false;            ///< Whether the drive shown has a disk in it; `false` at the start.
  int m_nFixedZoneMinutes = 0;            ///< An older setting's fixed time zone, minutes east of UTC; `0` at the start.
  /// Where each panel was left, in `PanelId`'s order; none, the layout's
  /// place, at the start.
  std::array<std::optional<nextstep::Point>, kPanelCount> m_PanelPlaces{};
};

/**
 * @brief The machine the Machine panel has chosen (`Setting::Machine`), whose
 *        ROMs Choose ROM... lists and whose picture and name its panel shows.
 * @param values The values.
 * @return Its entry in `next::kMachines`; the first for a choice past them.
 */
[[nodiscard]] const next::Machine &ChosenMachine(const MenuValues &values);

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_MENU_VALUES_HPP_
