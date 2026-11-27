/**
 * @file kiosk.hpp
 * @brief Starting, stopping and restarting the NeXT from the admin, in the order the Python service's `kiosk.py` takes.
 *
 * A stop holds the NeXT down first, then shuts NeXTSTEP down the way a person
 * would: the power key, and a check for its Power panel every few seconds until
 * the NeXT has switched itself off. A guest that may still be starting is
 * watched until it shows its Workspace or its screen stands still before the
 * key goes in, because NeXTSTEP drops the key while it brings up its window
 * server. A NeXT whose screen is one color never came up, so there is no
 * NeXTSTEP to ask, and it is switched off at once. A start lets the NeXT come
 * back. A restart is a stop and then a start, never a reset, so NeXTSTEP's
 * disks are left clean.
 *
 * Held means the admin switched the NeXT off and has not switched it on
 * since. In the kernel a NeXT that is off waits for a key, so somebody at the
 * Pi can switch it on again; the hold then ends by itself, since it belongs
 * to the start of the NeXT it was put on (`EmulatorSource::Starts()`).
 *
 * Each outcome names what happened as one of the `told()` reasons the page
 * turns into a sentence (`interface/lang/` in phranck/previously). Pure, so
 * `kiosk_test.cpp` tests the order of every step on the host with a
 * stand-in for the emulator.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_EMULATOR_KIOSK_HPP_
#define PRVSLY_INTERFACE_ADMIN_EMULATOR_KIOSK_HPP_

#include "core/next/next_shutdown.hpp"
#include "interface/admin-emulator/emulator_source.hpp"

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace prvsly::admin {

/// How long the guest has to shut down after the power key, in seconds: `120`, the same wait the Pi's own switching off gives the NeXT (`next::NextShutdown::kWaitSeconds`). NeXTSTEP flushes and unmounts at its own pace, and a guest still writing is the one case where waiting longer is right.
inline constexpr double kShutdownSeconds = next::NextShutdown::kWaitSeconds;

/// How often the kiosk looks while it waits, in seconds: `1`.
inline constexpr double kPollSeconds = 1.0;

/// How many looks pass between requests to answer a recognized Power panel: `4`, and the first comes at the fourth look. The emulator checks the panel before sending Return.
inline constexpr std::uint32_t kConfirmEveryPolls = 4;

/// How long the screen has to stand still before the power key goes in to a NeXT that may still be starting, in seconds: `15`. In twelve boots measured on a Pi 4 and a Pi 5 on 23.10.2026 it never stood still for longer than 8 seconds before the Workspace, and the clock in the dock turns over once a minute.
inline constexpr std::uint32_t kStillSeconds = 15;

/// From what age a NeXT counts as started however its screen looks, in seconds: `180`, more than twice the slowest of those boots, which reached its Workspace after 82 seconds.
inline constexpr std::uint32_t kBootedAfterSeconds = 180;

/// How long a NeXT that is switched off at once has to go, in looks of `kPollSeconds`: `15`.
inline constexpr std::uint32_t kSwitchOffPolls = 15;

/// The NeXT was not running, and is now held off: the stop finished.
inline constexpr std::string_view kReasonWasNotRunning = "emulator.was-not-running";
/// Its screen showed nothing, so it was switched off at once, and is held off: the stop finished.
inline constexpr std::string_view kReasonEndedBecauseBlank = "emulator.ended-because-blank";
/// Its screen showed nothing and it would not even be switched off: the stop failed.
inline constexpr std::string_view kReasonBlankAndWillNotEnd = "emulator.blank-and-will-not-end";
/// The power key could not be pressed, so nothing changed and nothing is held: the stop failed.
inline constexpr std::string_view kReasonPowerKeyRefused = "emulator.power-key-refused";
/// NeXTSTEP has not shut down within the wait; the NeXT stays held: the stop failed, with the wait's `seconds`.
inline constexpr std::string_view kReasonStillShuttingDown = "guest.still-shutting-down";
/// NeXTSTEP shut itself down and the NeXT is held off: the stop finished.
inline constexpr std::string_view kReasonShutItselfDown = "guest.shut-itself-down";
/// The NeXT already runs: the start finished.
inline constexpr std::string_view kReasonAlreadyRunning = "emulator.already-running";
/// The NeXT is switched on and coming back: the start finished.
inline constexpr std::string_view kReasonOnItsWayBack = "emulator.on-its-way-back";

/** @brief What came of a start, a stop or a restart. */
struct KioskOutcome {
  bool finished = false;   ///< Whether it did what was asked; `false` by default. The route answers `200` if it did and `409` if not.
  std::string_view reason{};  ///< What happened: one of the `kReason` names above; empty by default.
  /// The wait that ran out, in whole seconds, for `kReasonStillShuttingDown`; none for every other reason, and by default.
  std::optional<std::uint32_t> seconds{};
};

/** @brief The NeXT as the admin starts and stops it. */
class Kiosk {
public:
  /**
   * @brief The kiosk over an emulator.
   * @param emulator The emulator; it outlives the kiosk.
   */
  explicit Kiosk(EmulatorSource &emulator) : m_pEmulator(&emulator) {}

  /**
   * @brief Shuts NeXTSTEP down properly and holds the NeXT off afterwards.
   *
   * The hold goes on before the key, so the NeXT is held whatever comes of it,
   * except where the key could not be pressed, which leaves everything as it
   * was.
   *
   * @param timeout_seconds How long the guest has after the power key; `kShutdownSeconds` by default.
   * @return `kReasonWasNotRunning`, `kReasonEndedBecauseBlank` or `kReasonShutItselfDown` finished; `kReasonBlankAndWillNotEnd`, `kReasonPowerKeyRefused` or `kReasonStillShuttingDown` not.
   */
  KioskOutcome Stop(double timeout_seconds = kShutdownSeconds);

  /**
   * @brief Lets the NeXT come back, and ends the hold.
   * @return `kReasonAlreadyRunning` or `kReasonOnItsWayBack`, finished either way.
   */
  KioskOutcome Start();

  /**
   * @brief Shuts NeXTSTEP down properly and lets the NeXT come straight back.
   * @param timeout_seconds As for `Stop()`.
   * @return The stop's outcome where it did not finish, which starts nothing; otherwise the start's.
   */
  KioskOutcome Restart(double timeout_seconds = kShutdownSeconds);

  /**
   * @brief Whether the admin holds the NeXT off.
   * @return `true` from a `Stop()` until a `Start()`, while the NeXT has not started since; `false` otherwise, and at the start.
   */
  [[nodiscard]] bool Held() const;

private:
  /** @brief Puts the hold on, for the NeXT's start that runs now. */
  void Hold();

  /**
   * @brief Whether the screen shows anything at all.
   * @return `true` where something is drawn, `false` where it is one color, and none where it could not be read.
   */
  [[nodiscard]] std::optional<bool> LooksAlive();

  /**
   * @brief Switches off a NeXT that never came up, and waits for it to go.
   * @return `true` once it went, or if it did not run; `false` if it could not be asked or did not go within `kSwitchOffPolls` looks.
   */
  bool SwitchOffAtOnce();

  /**
   * @brief Waits until a NeXT that may still be starting can take the power key.
   *
   * Returns at once for a NeXT old enough to have started, for one that
   * shows its Workspace, and for a screen that cannot be read; otherwise once
   * the Workspace shows, the screen has stood still for `kStillSeconds`, the
   * NeXT is old enough after all, or it has gone. Still means the same picture
   * byte for byte. The Workspace ends the wait because NeXTSTEP has its window
   * server up by then, whatever else moves on the screen, such as a text
   * field's blinking cursor.
   */
  void WaitForAStillScreen();

  /**
   * @brief Whether NeXTSTEP shows its Workspace, as the emulator last saw it (`EmulatorRun::screen`).
   * @return `true` where the Workspace Manager is the active application (`next::Screen::Workspace`); `false` for any other screen.
   */
  [[nodiscard]] bool WorkspaceShown() const;

  /**
   * @brief Waits for the NeXT to switch itself off, asking to answer its
   *        recognized Power panel every `kConfirmEveryPolls` looks.
   * @param timeout_seconds How long in all.
   * @return `true` once it is off; `false` if it still runs when the time is up.
   */
  bool WaitForShutdown(double timeout_seconds);

  /**
   * @brief Keeps a picture to compare the next with.
   * @param picture The picture, or none.
   */
  void Remember(const std::optional<png::RgbImage> &picture);

  /**
   * @brief Whether a picture is the one kept.
   * @param picture The picture, or none.
   * @return `true` if both are there and the same in size and every byte.
   */
  [[nodiscard]] bool SameAsRemembered(const std::optional<png::RgbImage> &picture) const;

  EmulatorSource *m_pEmulator;            ///< The emulator; never null.
  bool m_bHeld = false;                   ///< Whether a stop put the hold on and no start took it off; `false` at the start.
  std::uint32_t m_nHeldStart = 0;         ///< The NeXT's start the hold belongs to (`EmulatorSource::Starts()`); `0` at the start.
  std::vector<std::uint8_t> m_Remembered{};  ///< The picture a still screen is compared with; empty at the start.
  int m_nRememberedWidth = 0;             ///< Its columns; `0`, none kept, at the start.
  int m_nRememberedHeight = 0;            ///< Its rows; `0` at the start.
};

/**
 * @brief Whether every pixel of a picture is the same.
 * @param picture The picture.
 * @return `true` if it has pixels and they are all the first one's color; `false` otherwise.
 */
[[nodiscard]] bool OneColor(const png::RgbImage &picture);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_EMULATOR_KIOSK_HPP_
