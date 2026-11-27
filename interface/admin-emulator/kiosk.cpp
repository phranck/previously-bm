/**
 * @file kiosk.cpp
 * @brief Starting, stopping and restarting the NeXT: see `kiosk.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-emulator/kiosk.hpp"

#include "core/next/next_screen.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace prvsly::admin {

bool OneColor(const png::RgbImage &picture) {
  if (picture.rgb.size() < png::kBytesPerPixel) {
    return false;
  }
  const std::span<const std::uint8_t> first = picture.rgb.first(png::kBytesPerPixel);
  for (std::size_t place = png::kBytesPerPixel; place + png::kBytesPerPixel <= picture.rgb.size(); place += png::kBytesPerPixel) {
    if (!std::ranges::equal(picture.rgb.subspan(place, png::kBytesPerPixel), first)) {
      return false;
    }
  }
  return true;
}

bool Kiosk::Held() const { return m_bHeld && m_pEmulator->Starts() == m_nHeldStart; }

void Kiosk::Hold() {
  m_bHeld = true;
  m_nHeldStart = m_pEmulator->Starts();
}

std::optional<bool> Kiosk::LooksAlive() {
  const std::optional<png::RgbImage> picture = m_pEmulator->Screen();
  if (!picture) {
    return std::nullopt;
  }
  return !OneColor(*picture);
}

bool Kiosk::SwitchOffAtOnce() {
  const std::uint32_t start = m_pEmulator->Starts();
  if (!m_pEmulator->Running()) {
    return true;
  }
  if (!m_pEmulator->SwitchOff()) {
    return false;
  }
  // Gone means this start of the NeXT is gone: one that started since is a different one.
  for (std::uint32_t look = 0; look < kSwitchOffPolls; ++look) {
    if (!m_pEmulator->Running() || m_pEmulator->Starts() != start) {
      return true;
    }
    m_pEmulator->Wait(kPollSeconds);
  }
  return false;
}

void Kiosk::Remember(const std::optional<png::RgbImage> &picture) {
  if (!picture) {
    m_Remembered.clear();
    m_nRememberedWidth = 0;
    m_nRememberedHeight = 0;
    return;
  }
  m_Remembered.assign(picture->rgb.begin(), picture->rgb.end());
  m_nRememberedWidth = picture->width;
  m_nRememberedHeight = picture->height;
}

bool Kiosk::SameAsRemembered(const std::optional<png::RgbImage> &picture) const {
  return picture && m_nRememberedWidth != 0 && picture->width == m_nRememberedWidth && picture->height == m_nRememberedHeight && std::ranges::equal(picture->rgb, m_Remembered);
}

void Kiosk::WaitForAStillScreen() {
  const std::optional<std::uint32_t> age = m_pEmulator->UptimeSeconds();
  if (!age || *age >= kBootedAfterSeconds || WorkspaceShown()) {
    return;
  }
  const std::optional<png::RgbImage> first = m_pEmulator->Screen();
  if (!first) {
    return;
  }
  Remember(first);
  std::uint32_t still = 0;
  const auto looks = static_cast<std::uint32_t>(static_cast<double>(kBootedAfterSeconds - *age) / kPollSeconds);
  for (std::uint32_t look = 0; look < looks; ++look) {
    m_pEmulator->Wait(kPollSeconds);
    if (!m_pEmulator->Running() || WorkspaceShown()) {
      return;
    }
    const std::optional<png::RgbImage> now = m_pEmulator->Screen();
    still = SameAsRemembered(now) ? still + static_cast<std::uint32_t>(kPollSeconds) : 0;
    Remember(now);
    if (still >= kStillSeconds) {
      return;
    }
  }
}

bool Kiosk::WorkspaceShown() const { return m_pEmulator->Run().screen == next::Screen::Workspace; }

bool Kiosk::WaitForShutdown(double timeout_seconds) {
  const auto looks = std::max<std::uint32_t>(1, static_cast<std::uint32_t>(timeout_seconds / kPollSeconds));
  for (std::uint32_t look = 0; look < looks; ++look) {
    if (!m_pEmulator->Running()) {
      return true;
    }
    if (look % kConfirmEveryPolls == kConfirmEveryPolls - 1) {
      static_cast<void>(m_pEmulator->PressConfirm());  // the emulator checks the panel at its next tick
    }
    m_pEmulator->Wait(kPollSeconds);
  }
  return !m_pEmulator->Running();
}

KioskOutcome Kiosk::Stop(double timeout_seconds) {
  Hold();
  if (!m_pEmulator->Running()) {
    return {.finished = true, .reason = kReasonWasNotRunning};
  }
  // A NeXT that never came up has no NeXTSTEP for the power key to reach, and waiting for one would only spend the whole timeout.
  if (LooksAlive() == false) {
    const bool gone = SwitchOffAtOnce();
    return gone ? KioskOutcome{.finished = true, .reason = kReasonEndedBecauseBlank} : KioskOutcome{.finished = false, .reason = kReasonBlankAndWillNotEnd};
  }
  WaitForAStillScreen();
  if (!m_pEmulator->PressPower()) {
    m_bHeld = false;
    return {.finished = false, .reason = kReasonPowerKeyRefused};
  }
  if (!WaitForShutdown(timeout_seconds)) {
    return {.finished = false, .reason = kReasonStillShuttingDown, .seconds = static_cast<std::uint32_t>(std::lround(timeout_seconds))};
  }
  return {.finished = true, .reason = kReasonShutItselfDown};
}

KioskOutcome Kiosk::Start() {
  m_bHeld = false;
  if (m_pEmulator->Running()) {
    return {.finished = true, .reason = kReasonAlreadyRunning};
  }
  static_cast<void>(m_pEmulator->SwitchOn());  // an emulator that cannot start the NeXT says so in the status, as console_active
  return {.finished = true, .reason = kReasonOnItsWayBack};
}

KioskOutcome Kiosk::Restart(double timeout_seconds) {
  const KioskOutcome stopped = Stop(timeout_seconds);
  if (!stopped.finished) {
    return stopped;
  }
  return Start();
}

}  // namespace prvsly::admin
