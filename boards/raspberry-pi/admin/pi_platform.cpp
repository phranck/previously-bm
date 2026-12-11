/**
 * @file pi_platform.cpp
 * @brief The Pi as the machine under the admin: see `pi_platform.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/pi_platform.hpp"

#include "boards/raspberry-pi/circle/headers.hpp"
#include "boards/raspberry-pi/display/board/plugged_ports.hpp"
#include "boards/raspberry-pi/network/name.hpp"
#include "boards/raspberry-pi/picture/published_picture.hpp"
#include "boards/raspberry-pi/storage/card.hpp"
#include "core/network/qualified_name.hpp"
#include "core/settings/settings.h"
#include "host/system.h"

#include "emulator/previous/machine/next_machine.h"
#include "prvsly_test_api.h"

#include <circle/sched/scheduler.h>
#include <circle/timer.h>

#include <algorithm>
#include <array>
#include <cstring>

namespace prvsly {

namespace {

/**
 * @brief The HDMI ports a display is plugged into, as each port's `HOTPLUG`
 *        says (`kms::DisplayPlugged()`).
 *
 * A read of a status register, which changes nothing on the port. On a Pi 5
 * that started without a display, the HDMI sound reads the same bit of both
 * ports at its start (`Pi4HdmiSound::ConnectedPort()`), and the start goes on.
 *
 * @return A bit for each port of the board's port table (`kms::Ports`): bit
 *         `0` for HDMI0, bit `1` for HDMI1; `0` without a display.
 */
std::uint8_t HdmiDisplays() {
  const std::array<bool, kms::Ports.size()> plugged = kms::PluggedPorts();
  std::uint8_t ports = 0;
  for (unsigned port = 0; port < plugged.size(); ++port) {
    if (plugged.at(port)) {
      ports = static_cast<std::uint8_t>(ports | (1U << port));
    }
  }
  return ports;
}

}  // namespace

PiPlatform::PiPlatform() {
  prvsly_next_card_path(m_ConfigPath.data(), static_cast<unsigned>(m_ConfigPath.size()), "", PRVSLY_NEXT_CONFIG_FILE);
  m_Boot.Draw(*this);
}

std::string_view PiPlatform::Hostname() const {
  CNetSubSystem *network = CNetSubSystem::Get();
  const char *domain = network != nullptr ? network->GetConfig()->GetDomainName() : "";
  return QualifiedName(NetworkName(), domain, m_Hostname);
}

std::string_view PiPlatform::Product() const { return PRVSLY_PRODUCT; }

std::string_view PiPlatform::Version() const { return PRVSLY_VERSION; }

bool PiPlatform::ConfigReadable() const {
  // A `root` setting may name the card's volume, as in `SD:/next`; the card's calls add it themselves.
  std::string_view path{m_ConfigPath.data()};
  const std::string_view volume = card::Volume();
  if (path.starts_with(volume) && path.substr(volume.size()).starts_with(':')) {
    path.remove_prefix(volume.size() + 1);
  }
  return !path.empty() && card::Stat(path, nullptr) == card::Result::Ok;
}

admin::MachineFacts PiPlatform::Facts() const {
  // The name the Control Board shows too, so the status, UTCP and the web UI name
  // a Compute Module as `Raspberry Pi CM4` rather than Circle's name.
  return {.model = prvsly_board_name(),
          .commit = PRVSLY_COMMIT,
          .uptime_seconds = CTimer::Get()->GetUptime(),
          .test_build = PRVSLY_TEST_API != 0,
          .boot = m_Boot.View(),
          .secondary_core_scheduler_calls = CScheduler::Get()->GetSecondaryCoreCalls(),
          .hdmi_displays = HdmiDisplays(),
          .picture = PublishedPicture()};
}

void PiPlatform::Power(admin::PowerAction action) {
  switch (action) {
    case admin::PowerAction::kRestart:
      prvsly_next_request_power(PRVSLY_POWER_RESTART);
      break;
    case admin::PowerAction::kRestartAtOnce:
      prvsly_next_request_restart_at_once();
      break;
    case admin::PowerAction::kPowerOff:
      prvsly_next_request_power(PRVSLY_POWER_OFF);
      break;
  }
}

bool PiPlatform::FillRandom(std::span<std::uint8_t> out) {
  for (std::size_t done = 0; done < out.size();) {
    const u32 number = m_Random.GetNumber();
    const std::size_t count = std::min(sizeof number, out.size() - done);
    std::memcpy(out.subspan(done, count).data(), &number, count);
    done += count;
  }
  return true;
}

}  // namespace prvsly
