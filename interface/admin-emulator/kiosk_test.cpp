/**
 * @file kiosk_test.cpp
 * @brief Tests starting, stopping and restarting the NeXT (`kiosk.hpp`): the order of every step, which is the whole of the design, as the Python service's `tests/test_kiosk.py` tests it.
 *
 * The emulator is a `FixedEmulator`, whose waits take no time and whose NeXT
 * does what each test sets; what the kiosk asked of it, and after how many
 * waits, is what is checked.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_screen.hpp"
#include "core/testing/check.hpp"
#include "interface/admin-emulator/fixed_emulator.hpp"
#include "interface/admin-emulator/kiosk.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace {

using prvsly::admin::FixedEmulator;
using prvsly::admin::Kiosk;
using prvsly::admin::KioskOutcome;
using prvsly::admin::kAskedConfirm;
using prvsly::admin::kAskedPower;
using prvsly::admin::kAskedSwitchOff;
using prvsly::admin::kAskedSwitchOn;
using prvsly::test::Check;

constexpr const char *kName = "kiosk";
constexpr std::uint32_t kStarting = 45;           ///< The age of a NeXT that may still be starting, in seconds.
constexpr double kShortTimeout = 3.0;             ///< A wait for the guest that runs out quickly, in seconds.
constexpr double kLongTimeout = 60.0;             ///< A wait for the guest that does not, in seconds.
constexpr std::uint32_t kSlowGuestWaits = 9;      ///< A guest that takes nine looks to go.
constexpr std::uint32_t kFiveWaits = 5;           ///< A guest that takes five.
constexpr std::uint32_t kWorkspaceWaits = 4;      ///< The looks a starting guest takes to show its Workspace, fewer than `kStillSeconds`.
constexpr std::uint32_t kBlack = 0x000000;        ///< A color of the screen.
constexpr std::uint32_t kGray = 0xAAAAAA;         ///< Another.
constexpr std::uint32_t kWhite = 0xFFFFFF;        ///< And a third.

/** @brief An emulator that tells the kiosk's hold when the power key goes down. */
class Watching final : public prvsly::admin::EmulatorSource {
public:
  /** @brief Watches over an emulator. @param inner The emulator. */
  explicit Watching(FixedEmulator &inner) : m_pInner(&inner) {}

  const Kiosk *kiosk = nullptr;    ///< The kiosk whose hold is read; none at the start.
  std::optional<bool> held_at_power;  ///< Whether it held the NeXT when the power key went down; none until it did.
  bool switch_on_at_wait = false;  ///< Whether somebody switches the NeXT on at the next wait; `false` at the start.
  /// After how many waits NeXTSTEP shows its Workspace; none, never, at the start.
  std::optional<std::uint32_t> workspace_after_waits;

  /** @return As the inner one. */
  [[nodiscard]] prvsly::admin::EmulatorRun Run() const override { return m_pInner->Run(); }
  /** @return As the inner one, after noting the hold. */
  bool PressPower() override {
    held_at_power = kiosk != nullptr && kiosk->Held();
    return m_pInner->PressPower();
  }
  /** @return As the inner one. */
  bool PressConfirm() override { return m_pInner->PressConfirm(); }
  /** @return As the inner one. */
  bool SwitchOff() override { return m_pInner->SwitchOff(); }
  /** @return As the inner one. */
  bool SwitchOn() override { return m_pInner->SwitchOn(); }
  /** @return As the inner one. */
  bool StartWithFileSettings() override { return m_pInner->StartWithFileSettings(); }
  /** @return As the inner one. */
  [[nodiscard]] std::optional<prvsly::png::RgbImage> Screen() override { return m_pInner->Screen(); }
  /** @brief As the inner one, where somebody may switch the NeXT on meanwhile, or NeXTSTEP reach its Workspace. @param seconds How long. */
  void Wait(double seconds) override {
    m_pInner->Wait(seconds);
    if (workspace_after_waits && m_pInner->Waits() >= *workspace_after_waits) {
      m_pInner->SetShown(prvsly::next::Screen::Workspace);
    }
    if (switch_on_at_wait) {
      switch_on_at_wait = false;
      m_pInner->SwitchOn();
    }
  }

private:
  FixedEmulator *m_pInner;  ///< The emulator watched.
};

/**
 * @brief The waits that had passed when something was asked for the first time.
 * @param emulator The emulator.
 * @param what What was asked.
 * @return The waits; none if it was never asked.
 */
std::optional<std::uint32_t> FirstAsked(const FixedEmulator &emulator, std::string_view what) {
  for (const FixedEmulator::Asked &asked : emulator.AskedFor()) {
    if (asked.what == what) {
      return asked.waits;
    }
  }
  return std::nullopt;
}

void TestNothingIsHeldToBeginWith() {
  FixedEmulator emulator;
  const Kiosk kiosk(emulator);
  Check(!kiosk.Held(), kName, "nothing is held to begin with");
}

void TestStoppingHoldsBeforeItPresses() {
  FixedEmulator emulator;
  Watching watching(emulator);
  Kiosk kiosk(watching);
  watching.kiosk = &kiosk;
  static_cast<void>(kiosk.Stop());
  Check(watching.held_at_power == true, kName, "the hold is on before the power key goes down");
}

void TestStoppingPressesThePowerKeyOnceAndHolds() {
  FixedEmulator emulator;
  Kiosk kiosk(emulator);
  const KioskOutcome stopped = kiosk.Stop();
  Check(stopped.finished && stopped.reason == prvsly::admin::kReasonShutItselfDown && !stopped.seconds, kName, "a stop shuts the guest down");
  Check(emulator.TimesAsked(kAskedPower) == 1 && kiosk.Held() && !emulator.Running(), kName, "with one press of the power key, and the NeXT stays held");
}

void TestStoppingSomethingStoppedStillHoldsIt() {
  FixedEmulator emulator;
  emulator.SetRunning(false);
  Kiosk kiosk(emulator);
  const KioskOutcome stopped = kiosk.Stop();
  Check(stopped.finished && stopped.reason == prvsly::admin::kReasonWasNotRunning && kiosk.Held() && emulator.TimesAsked(kAskedPower) == 0, kName,
        "stopping a NeXT that does not run holds it, and presses nothing");
}

void TestAKeyThatDoesNotArriveChangesNothing() {
  FixedEmulator emulator;
  emulator.SetPowerWorks(false);
  Kiosk kiosk(emulator);
  const KioskOutcome stopped = kiosk.Stop();
  Check(!stopped.finished && stopped.reason == prvsly::admin::kReasonPowerKeyRefused && !kiosk.Held(), kName, "a power key that does not arrive leaves nothing held");
  Check(emulator.TimesAsked(kAskedConfirm) == 0, kName, "and no Return follows it, which would reach whatever is showing");
}

void TestAGuestThatDoesNotGoIsReported() {
  FixedEmulator emulator;
  emulator.SetGoesAfterWaits(std::nullopt);
  Kiosk kiosk(emulator);
  const KioskOutcome stopped = kiosk.Stop(kShortTimeout);
  Check(!stopped.finished && stopped.reason == prvsly::admin::kReasonStillShuttingDown && stopped.seconds == 3, kName, "a guest that does not go in time is reported with the wait");
  Check(kiosk.Held() && emulator.Running() && emulator.Waits() == 3, kName, "after the whole wait, and it stays held");
}

void TestWaitingGivesTheGuestTheWholeTimeout() {
  FixedEmulator emulator;
  emulator.SetGoesAfterWaits(kFiveWaits);
  Kiosk kiosk(emulator);
  Check(kiosk.Stop(kLongTimeout).finished && emulator.Waits() == kFiveWaits, kName, "a guest that takes five looks is given them");
}

void TestStartingLetsTheNextComeBack() {
  FixedEmulator emulator;
  Kiosk kiosk(emulator);
  static_cast<void>(kiosk.Stop());
  const KioskOutcome started = kiosk.Start();
  Check(started.finished && started.reason == prvsly::admin::kReasonOnItsWayBack && !kiosk.Held() && emulator.Running(), kName, "starting takes the hold off and the NeXT comes back");
  emulator.SetRunning(false);
  const KioskOutcome unheld = kiosk.Start();
  Check(unheld.reason == prvsly::admin::kReasonOnItsWayBack && emulator.TimesAsked(kAskedSwitchOn) == 2, kName,
        "a NeXT that went away on its own waits for a key, so a start switches it on too");
}

void TestStartingSomethingRunningSaysSo() {
  FixedEmulator emulator;
  Kiosk kiosk(emulator);
  const KioskOutcome started = kiosk.Start();
  Check(started.finished && started.reason == prvsly::admin::kReasonAlreadyRunning && emulator.TimesAsked(kAskedSwitchOn) == 0, kName, "starting a NeXT that runs says so and switches nothing");
}

void TestRestartingShutsDownAndComesBack() {
  FixedEmulator emulator;
  Kiosk kiosk(emulator);
  const KioskOutcome restarted = kiosk.Restart();
  Check(restarted.finished && restarted.reason == prvsly::admin::kReasonOnItsWayBack && emulator.TimesAsked(kAskedPower) == 1, kName, "a restart shuts the guest down with the power key");
  Check(!kiosk.Held() && emulator.Running() && emulator.Starts() == 2, kName, "and lets it come back as a new start");
}

void TestARestartThatCannotShutDownStartsNothing() {
  FixedEmulator emulator;
  emulator.SetGoesAfterWaits(std::nullopt);
  Kiosk kiosk(emulator);
  const KioskOutcome restarted = kiosk.Restart(kShortTimeout);
  Check(!restarted.finished && restarted.reason == prvsly::admin::kReasonStillShuttingDown && kiosk.Held() && emulator.TimesAsked(kAskedSwitchOn) == 0, kName,
        "a restart whose guest does not go starts nothing beside it");
}

void TestTheConfirmationIsPressedAgainUntilTheGuestGoes() {
  FixedEmulator emulator;
  emulator.SetGoesAfterWaits(kSlowGuestWaits);
  Kiosk kiosk(emulator);
  static_cast<void>(kiosk.Stop());
  Check(!emulator.AskedFor().empty() && emulator.AskedFor().front().what == kAskedPower && emulator.TimesAsked(kAskedConfirm) > 1, kName,
        "Return is pressed again until a slow guest goes");
  Check(FirstAsked(emulator, kAskedPower) == 0 && FirstAsked(emulator, kAskedConfirm) == prvsly::admin::kConfirmEveryPolls - 1, kName,
        "the first Return waits for the panel, three looks after the key");
}

void TestAGuestThatNeverStartedIsSwitchedOffAtOnce() {
  FixedEmulator emulator;
  const std::array<std::uint32_t, 2> blank{kBlack, kBlack};
  emulator.SetScreens(blank);
  Kiosk kiosk(emulator);
  const KioskOutcome stopped = kiosk.Stop();
  Check(stopped.finished && stopped.reason == prvsly::admin::kReasonEndedBecauseBlank && emulator.TimesAsked(kAskedPower) == 0 && emulator.TimesAsked(kAskedSwitchOff) == 1, kName,
        "a NeXT whose screen is one color is switched off at once, without the power key");
  Check(kiosk.Held() && !emulator.Running(), kName, "and stays held");
}

void TestABlankNextThatWillNotGoIsReported() {
  const std::array<std::uint32_t, 2> blank{kWhite, kWhite};
  FixedEmulator refusing;
  refusing.SetScreens(blank);
  refusing.SetSwitchOffWorks(false);
  Kiosk refused(refusing);
  Check(refused.Stop().reason == prvsly::admin::kReasonBlankAndWillNotEnd, kName, "a blank NeXT that cannot be switched off is reported");
  FixedEmulator staying;
  staying.SetScreens(blank);
  staying.SetGoesAfterWaits(std::nullopt);
  Kiosk stays(staying);
  const KioskOutcome stopped = stays.Stop();
  Check(!stopped.finished && stopped.reason == prvsly::admin::kReasonBlankAndWillNotEnd && staying.Waits() == prvsly::admin::kSwitchOffPolls, kName,
        "and so is one that does not go after being switched off");
}

void TestOneSwitchedOnMeanwhileCountsAsGone() {
  FixedEmulator emulator;
  const std::array<std::uint32_t, 2> blank{kBlack, kBlack};
  emulator.SetScreens(blank);
  emulator.SetGoesAfterWaits(std::nullopt);
  Watching watching(emulator);
  watching.switch_on_at_wait = true;
  Kiosk kiosk(watching);
  Check(kiosk.Stop().reason == prvsly::admin::kReasonEndedBecauseBlank, kName, "a NeXT that started anew while it was being switched off counts as gone");
  Check(!kiosk.Held(), kName, "and the hold belongs to the start it was put on, not to the new one");
}

void TestAScreenThatCannotBeReadIsShutDownTheUsualWay() {
  FixedEmulator emulator;
  emulator.SetScreens({});
  Kiosk kiosk(emulator);
  Check(kiosk.Stop().finished && emulator.TimesAsked(kAskedPower) == 1, kName, "a screen that cannot be read is shut down with the power key");
}

void TestAGuestStillStartingGetsTheKeyOnceItsScreenStandsStill() {
  FixedEmulator emulator;
  emulator.SetUptime(kStarting);
  // The look whether anything is drawn, then three changes, then a screen that stands still.
  const std::array<std::uint32_t, 10> screens{kBlack, kGray, kBlack, kWhite, kGray, kWhite, kWhite, kGray, kGray, kBlack};
  emulator.SetScreens(screens);
  Kiosk kiosk(emulator);
  const KioskOutcome stopped = kiosk.Stop();
  Check(stopped.finished && stopped.reason == prvsly::admin::kReasonShutItselfDown, kName, "a guest that is still starting is shut down");
  Check(FirstAsked(emulator, kAskedPower) == 3 + prvsly::admin::kStillSeconds, kName, "once its screen has stood still for 15 seconds");
}

void TestAGuestUpForMinutesGetsTheKeyAtOnce() {
  FixedEmulator emulator;
  emulator.SetUptime(prvsly::admin::kBootedAfterSeconds);
  emulator.SetChangingScreen();
  Kiosk kiosk(emulator);
  static_cast<void>(kiosk.Stop());
  Check(FirstAsked(emulator, kAskedPower) == 0, kName, "a guest up for three minutes gets the key at once, whatever its screen does");
}

void TestAGuestAtItsWorkspaceGetsTheKeyAtOnce() {
  FixedEmulator emulator;
  emulator.SetUptime(kStarting);
  emulator.SetChangingScreen();
  emulator.SetShown(prvsly::next::Screen::Workspace);
  Kiosk kiosk(emulator);
  Check(kiosk.Stop().finished && FirstAsked(emulator, kAskedPower) == 0, kName,
        "a guest that shows its Workspace gets the key at once, though a cursor blinks on its screen");
}

void TestAGuestReachingItsWorkspaceGetsTheKeyThen() {
  FixedEmulator emulator;
  emulator.SetUptime(kStarting);
  emulator.SetChangingScreen();
  Watching watching(emulator);
  watching.workspace_after_waits = kWorkspaceWaits;
  Kiosk kiosk(watching);
  Check(kiosk.Stop().finished && FirstAsked(emulator, kAskedPower) == kWorkspaceWaits, kName,
        "a guest still starting gets the key the moment its Workspace shows");
}

void TestAStartingScreenThatCannotBeReadDoesNotHoldTheKeyBack() {
  FixedEmulator emulator;
  emulator.SetUptime(kStarting);
  emulator.SetScreens({});
  Kiosk kiosk(emulator);
  static_cast<void>(kiosk.Stop());
  Check(FirstAsked(emulator, kAskedPower) == 0, kName, "a starting guest whose screen cannot be read gets the key at once");
}

void TestAScreenThatNeverStandsStillGetsTheKeyInTheEnd() {
  FixedEmulator emulator;
  emulator.SetUptime(kStarting);
  emulator.SetChangingScreen();
  Kiosk kiosk(emulator);
  Check(kiosk.Stop().finished && FirstAsked(emulator, kAskedPower) == prvsly::admin::kBootedAfterSeconds - kStarting, kName,
        "a screen on which something always moves gets the key once the guest is old enough");
}

void TestTheHoldEndsWhenSomebodySwitchesTheNextOn() {
  FixedEmulator emulator;
  Kiosk kiosk(emulator);
  static_cast<void>(kiosk.Stop());
  Check(kiosk.Held(), kName, "a stopped NeXT is held");
  static_cast<void>(emulator.SwitchOn());
  Check(!kiosk.Held(), kName, "until somebody at the Pi switches it on again");
}

void TestOneColor() {
  const std::array<std::uint8_t, 6> two{0, 0, 0, 1, 0, 0};
  const std::array<std::uint8_t, 6> one{7, 8, 9, 7, 8, 9};
  Check(!prvsly::admin::OneColor({.width = 2, .height = 1, .rgb = two}) && prvsly::admin::OneColor({.width = 2, .height = 1, .rgb = one}), kName,
        "a picture is one color only if every pixel is the first one's");
  Check(!prvsly::admin::OneColor({}), kName, "and a picture without pixels is not");
}

}  // namespace

int main() {
  TestNothingIsHeldToBeginWith();
  TestStoppingHoldsBeforeItPresses();
  TestStoppingPressesThePowerKeyOnceAndHolds();
  TestStoppingSomethingStoppedStillHoldsIt();
  TestAKeyThatDoesNotArriveChangesNothing();
  TestAGuestThatDoesNotGoIsReported();
  TestWaitingGivesTheGuestTheWholeTimeout();
  TestStartingLetsTheNextComeBack();
  TestStartingSomethingRunningSaysSo();
  TestRestartingShutsDownAndComesBack();
  TestARestartThatCannotShutDownStartsNothing();
  TestTheConfirmationIsPressedAgainUntilTheGuestGoes();
  TestAGuestThatNeverStartedIsSwitchedOffAtOnce();
  TestABlankNextThatWillNotGoIsReported();
  TestOneSwitchedOnMeanwhileCountsAsGone();
  TestAScreenThatCannotBeReadIsShutDownTheUsualWay();
  TestAGuestStillStartingGetsTheKeyOnceItsScreenStandsStill();
  TestAGuestUpForMinutesGetsTheKeyAtOnce();
  TestAGuestAtItsWorkspaceGetsTheKeyAtOnce();
  TestAGuestReachingItsWorkspaceGetsTheKeyThen();
  TestAStartingScreenThatCannotBeReadDoesNotHoldTheKeyBack();
  TestAScreenThatNeverStandsStillGetsTheKeyInTheEnd();
  TestTheHoldEndsWhenSomebodySwitchesTheNextOn();
  TestOneColor();
  return prvsly::test::Finish();
}
