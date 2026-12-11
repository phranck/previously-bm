/**
 * @file fixed_emulator.hpp
 * @brief An emulator for tests and the desktop admin: its NeXT does what it is set to do, and a wait takes no time.
 *
 * It starts as a NeXT that has been running for an hour, shows a picture of
 * two colors, and switches itself off one wait after its power key or after
 * being switched off, so the desktop admin answers like a Pi whose NeXTSTEP
 * shuts down at once. A test sets what it needs: whether the NeXT runs, how
 * old it is, the dialog it waits in, what NeXTSTEP shows, after how many waits it goes, or never,
 * which keys reach it, and the pictures its screen shows in turn. It records what it was asked and
 * after how many waits.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_EMULATOR_FIXED_EMULATOR_HPP_
#define PRVSLY_INTERFACE_ADMIN_EMULATOR_FIXED_EMULATOR_HPP_

#include "core/next/next_dialog.hpp"
#include "core/next/next_screen.hpp"
#include "interface/admin-emulator/emulator_source.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace prvsly::admin {

/// What a `FixedEmulator` was asked, as `FixedEmulator::Asked` records it: the power key.
inline constexpr std::string_view kAskedPower = "power";
/// Return, the Power panel's default button.
inline constexpr std::string_view kAskedConfirm = "confirm";
/// To switch the NeXT off at once.
inline constexpr std::string_view kAskedSwitchOff = "switch-off";
/// To switch the NeXT on.
inline constexpr std::string_view kAskedSwitchOn = "switch-on";
/// To start the NeXT with the settings in `previous.cfg`.
inline constexpr std::string_view kAskedFileSettings = "file-settings";

/** @brief An emulator whose NeXT does what it is set to do. */
class FixedEmulator final : public EmulatorSource {
public:
  /** @brief One thing the emulator was asked. */
  struct Asked {
    std::string_view what{};  ///< One of the `kAsked` names; empty by default.
    std::uint32_t waits = 0;  ///< How many waits had passed when it was asked; `0` by default.
  };

  /// The columns of the pictures its screen shows: `2`, so a picture can be of one color or of two.
  static constexpr int kScreenWidth = 2;
  /// Their rows: `1`.
  static constexpr int kScreenHeight = 1;
  /// The columns of a picture after `SetLargeScreen()`: `256`.
  static constexpr int kLargeScreenWidth = 256;
  /// Its rows: `256`, so its noise takes `196608` bytes, which a PNG cannot make much smaller: three pieces of a connection's wire (`kWireBytesMax`, `65536`), which `emulator_routes_test.cpp` checks.
  static constexpr int kLargeScreenHeight = 256;

  /** @brief A NeXT that has been running for `kRunningForSeconds`, showing a picture of two colors. */
  FixedEmulator() { SetScreens(kDefaultScreen); }

  /**
   * @brief The NeXT's run as it is set.
   * @return Whether it runs, as `SetRunning()` set it or a switching on or off
   *         since made it, `true` by default; whether it can be switched on,
   *         as `SetReady()` set it, `true` by default; its starts, `1` at the
   *         start and one more for each switching on; its running seconds, as
   *         `SetUptime()` set them, `kRunningForSeconds` by default and `0`
   *         after a switching on, none while it does not run; its dialog,
   *         as `SetDialog()` set it, `next::Dialog::None` by default; and
   *         what NeXTSTEP shows, as `SetShown()` set it, `next::Screen::Other`
   *         by default; and what the Pi is about to do, as
   *         `SetPowerUnderWay()` set it, `PowerUnderWay::kNone` by default.
   */
  [[nodiscard]] EmulatorRun Run() const override {
    return {.running = m_bRunning,
            .ready = m_bReady,
            .starts = m_nStarts,
            .uptime = m_bRunning ? std::optional<std::uint32_t>(m_nUptime) : std::nullopt,
            .dialog = m_Dialog,
            .screen = m_Shown,
            .power = m_Power};
  }

  /**
   * @brief The power key: the NeXT goes the waits `SetGoesAfterWaits()` set later.
   * @return `false` if the NeXT does not run or `SetPowerWorks()` refused the key; `true` otherwise.
   */
  bool PressPower() override {
    Note(kAskedPower);
    if (!m_bRunning || !m_bPowerWorks) {
      return false;
    }
    Go();
    return true;
  }

  /**
   * @brief Return: recorded, and it changes nothing.
   * @return `true` while the NeXT runs; `false` otherwise.
   */
  bool PressConfirm() override {
    Note(kAskedConfirm);
    return m_bRunning;
  }

  /**
   * @brief Switches the NeXT off at once: it goes as after the power key.
   * @return `false` if `SetSwitchOffWorks()` refused it; `true` otherwise.
   */
  bool SwitchOff() override {
    Note(kAskedSwitchOff);
    if (!m_bSwitchOffWorks) {
      return false;
    }
    Go();
    return true;
  }

  /**
   * @brief Switches the NeXT on: it runs from now on, newly started.
   * @return `true`.
   */
  bool SwitchOn() override {
    Note(kAskedSwitchOn);
    m_bRunning = true;
    m_nUptime = 0;
    m_oGoesAtWait.reset();
    ++m_nStarts;
    return true;
  }

  /**
   * @brief A start with the settings in `previous.cfg`: recorded, and it changes nothing, since this NeXT has no settings.
   * @return `true`.
   */
  bool StartWithFileSettings() override {
    Note(kAskedFileSettings);
    return true;
  }

  /**
   * @brief The next picture of the screen: those `SetScreens()` set in turn, the last of them again and again, or a new one each time after `SetChangingScreen()`.
   * @return The picture, valid until the next call; none after `SetScreens()` with none.
   */
  [[nodiscard]] std::optional<png::RgbImage> Screen() override {
    if (m_bLarge) {
      ++m_nChanges;
      std::uint32_t noise = m_nChanges;
      for (std::uint8_t &byte : m_Large) {
        noise = noise * kNoiseMultiplier + kNoiseIncrement;
        byte = static_cast<std::uint8_t>(noise >> kNoiseShift);
      }
      return png::RgbImage{.width = kLargeScreenWidth, .height = kLargeScreenHeight, .rgb = m_Large};
    }
    if (m_bChanging) {
      ++m_nChanges;
      m_Changing = {static_cast<std::uint8_t>(m_nChanges), static_cast<std::uint8_t>(m_nChanges >> kByteBits), 0, 0, 0, 0};
      return png::RgbImage{.width = kScreenWidth, .height = kScreenHeight, .rgb = m_Changing};
    }
    if (m_Screens.empty()) {
      return std::nullopt;
    }
    const std::size_t shown = std::min(m_nScreensShown, m_Screens.size() - 1);
    ++m_nScreensShown;
    return png::RgbImage{.width = kScreenWidth, .height = kScreenHeight, .rgb = m_Screens.at(shown)};
  }

  /**
   * @brief A wait: no time passes, and the NeXT goes if its time has come.
   * @param seconds How long a wait on a machine would take; no time passes here.
   */
  void Wait([[maybe_unused]] double seconds) override {
    ++m_nWaits;
    if (m_oGoesAtWait && m_nWaits >= *m_oGoesAtWait) {
      m_bRunning = false;
      m_oGoesAtWait.reset();
    }
  }

  /** @brief Sets whether the NeXT runs. @param running `true` for a NeXT that runs. */
  void SetRunning(bool running) { m_bRunning = running; }

  /** @brief Sets whether the emulator can switch the NeXT on. @param ready `false` for one that cannot. */
  void SetReady(bool ready) { m_bReady = ready; }

  /** @brief Sets how long the NeXT has been running. @param seconds Whole seconds. */
  void SetUptime(std::uint32_t seconds) { m_nUptime = seconds; }

  /** @brief Sets the dialog the NeXT waits in. @param dialog The dialog. */
  void SetDialog(next::Dialog dialog) { m_Dialog = dialog; }

  /** @brief Sets which of the pictures a test waits for NeXTSTEP shows. @param shown The Workspace, the Power panel, or `next::Screen::Other` for neither. */
  void SetShown(next::Screen shown) { m_Shown = shown; }

  /** @brief Sets what the Pi is about to do. @param power A restart, a switching off, or `PowerUnderWay::kNone` for neither. */
  void SetPowerUnderWay(PowerUnderWay power) { m_Power = power; }

  /** @brief Sets whether the power key reaches the NeXT. @param works `false` for a key that does not. */
  void SetPowerWorks(bool works) { m_bPowerWorks = works; }

  /** @brief Sets whether the NeXT can be switched off at once. @param works `false` for one that cannot. */
  void SetSwitchOffWorks(bool works) { m_bSwitchOffWorks = works; }

  /** @brief Sets after how many waits the NeXT goes once its power key is pressed or it is switched off. @param waits The waits, `1` by default; none for a NeXT that never goes. */
  void SetGoesAfterWaits(std::optional<std::uint32_t> waits) { m_oGoesAfterWaits = waits; }

  /**
   * @brief Sets the pictures the screen shows in turn, each `kScreenWidth` by `kScreenHeight`, the last again and again.
   * @param colors Each picture's two pixels' colors as `0xRRGGBB`, two a picture; an odd last color is left out. None for a screen that cannot be read.
   */
  void SetScreens(std::span<const std::uint32_t> colors) {
    m_bChanging = false;
    m_nScreensShown = 0;
    m_Screens.clear();
    for (std::size_t pair = 0; pair + 1 < colors.size(); pair += 2) {
      const std::uint32_t left = colors[pair];       // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): the loop keeps pair + 1 inside
      const std::uint32_t right = colors[pair + 1];  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): as above
      m_Screens.push_back({Channel(left, kRedShift), Channel(left, kGreenShift), Channel(left, 0), Channel(right, kRedShift), Channel(right, kGreenShift), Channel(right, 0)});
    }
  }

  /** @brief Makes every picture of the screen differ from the one before, as a screen on which something always moves. */
  void SetChangingScreen() { m_bChanging = true; }

  /** @brief Makes every picture of the screen `kLargeScreenWidth` by `kLargeScreenHeight` pixels of noise, each unlike the one before, so its PNG takes several pieces of a connection's wire. */
  void SetLargeScreen() {
    m_bLarge = true;
    m_Large.assign(static_cast<std::size_t>(kLargeScreenWidth) * kLargeScreenHeight * png::kBytesPerPixel, 0);
  }

  /**
   * @brief How many waits have passed.
   * @return The count, from `0` at the start.
   */
  [[nodiscard]] std::uint32_t Waits() const { return m_nWaits; }

  /**
   * @brief What the emulator was asked, in order.
   * @return Each thing and the waits that had passed by then; none at the start.
   */
  [[nodiscard]] const std::vector<Asked> &AskedFor() const { return m_Asked; }

  /**
   * @brief How often one thing was asked.
   * @param what One of the `kAsked` names.
   * @return The count.
   */
  [[nodiscard]] std::size_t TimesAsked(std::string_view what) const {
    return static_cast<std::size_t>(std::ranges::count(m_Asked, what, &Asked::what));
  }

private:
  static constexpr std::uint32_t kRunningForSeconds = 3600;  ///< How long the NeXT has been running at the start: `3600` seconds, long past its boot.
  static constexpr unsigned kRedShift = 16;                  ///< Where red stands in `0xRRGGBB`.
  static constexpr unsigned kGreenShift = 8;                 ///< Where green stands.
  static constexpr unsigned kByteBits = 8;                   ///< The bits of a byte.
  static constexpr std::uint32_t kChannelMask = 0xFF;        ///< One channel's bits.
  static constexpr std::uint32_t kNoiseMultiplier = 1664525;  ///< The multiplier of the noise's linear congruential generator, Numerical Recipes' `1664525`.
  static constexpr std::uint32_t kNoiseIncrement = 1013904223;  ///< Its increment, Numerical Recipes' `1013904223`.
  static constexpr unsigned kNoiseShift = 24;                ///< Where the byte of a step is taken from: its top `8` bits, the most random of a generator modulo `2^32`.
  static constexpr std::array<std::uint32_t, 2> kDefaultScreen{0x000000, 0xAAAAAA};  ///< The picture at the start: black and light gray, two colors.

  /**
   * @brief One channel of a color.
   * @param color The color as `0xRRGGBB`.
   * @param shift Where the channel stands: `kRedShift`, `kGreenShift` or `0` for blue.
   * @return The channel, from `0` to `255`.
   */
  static std::uint8_t Channel(std::uint32_t color, unsigned shift) { return static_cast<std::uint8_t>((color >> shift) & kChannelMask); }

  /** @brief Records one thing asked. @param what One of the `kAsked` names. */
  void Note(std::string_view what) { m_Asked.push_back({.what = what, .waits = m_nWaits}); }

  /** @brief Lets the NeXT go the waits `SetGoesAfterWaits()` set from now. */
  void Go() {
    if (m_oGoesAfterWaits) {
      m_oGoesAtWait = m_nWaits + *m_oGoesAfterWaits;
    }
  }

  bool m_bRunning = true;                                  ///< Whether the NeXT runs; `true` at the start.
  bool m_bReady = true;                                    ///< Whether it can be switched on; `true` at the start.
  bool m_bPowerWorks = true;                               ///< Whether the power key reaches it; `true` at the start.
  bool m_bSwitchOffWorks = true;                           ///< Whether it can be switched off at once; `true` at the start.
  std::uint32_t m_nStarts = 1;                             ///< How often it started; `1` at the start.
  std::uint32_t m_nUptime = kRunningForSeconds;            ///< How long it has been running; `kRunningForSeconds` at the start.
  next::Dialog m_Dialog = next::Dialog::None;              ///< The dialog it waits in; `next::Dialog::None`, none, at the start.
  next::Screen m_Shown = next::Screen::Other;              ///< What NeXTSTEP shows; `next::Screen::Other`, neither the Workspace nor the Power panel, at the start.
  PowerUnderWay m_Power = PowerUnderWay::kNone;            ///< What the Pi is about to do; `PowerUnderWay::kNone`, neither a restart nor a switching off, at the start.
  std::uint32_t m_nWaits = 0;                              ///< The waits so far; `0` at the start.
  std::optional<std::uint32_t> m_oGoesAfterWaits = 1;      ///< After how many waits it goes once told to; `1` at the start.
  std::optional<std::uint32_t> m_oGoesAtWait{};            ///< At which wait it goes; none at the start.
  std::vector<std::vector<std::uint8_t>> m_Screens{};      ///< The pictures shown in turn; the default's at the start.
  std::size_t m_nScreensShown = 0;                         ///< How many have been shown; `0` at the start.
  bool m_bChanging = false;                                ///< Whether each picture differs from the last; `false` at the start.
  std::uint32_t m_nChanges = 0;                            ///< How many changing pictures were shown; `0` at the start.
  std::array<std::uint8_t, kScreenWidth * png::kBytesPerPixel> m_Changing{};  ///< The changing picture's bytes; all `0` at the start.
  bool m_bLarge = false;                                   ///< Whether each picture is a large one of noise (`SetLargeScreen()`); `false` at the start.
  std::vector<std::uint8_t> m_Large{};                     ///< The large picture's bytes; empty at the start.
  std::vector<Asked> m_Asked{};                            ///< What it was asked; nothing at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_EMULATOR_FIXED_EMULATOR_HPP_
