/**
 * @file pi_board_source.cpp
 * @brief The Pi as the board under the admin: see `pi_board_source.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/pi_board_source.hpp"

#include "boards/raspberry-pi/circle/clock.hpp"
#include "boards/raspberry-pi/storage/card.hpp"
#include "core/memory/megabytes.hpp"
#include "core/memory/span_at.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "interface/admin-board/supply_voltage.hpp"

#include <circle/bcmpropertytags.h>
#include <circle/cputhrottle.h>
#include <circle/memory.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <optional>
#include <string_view>

namespace prvsly {

namespace {

/// The bytes of the value the firmware answers `PROPTAG_GET_TEMPERATURE` and `PROPTAG_GET_THROTTLED` with: `4`, one 32-bit word.
constexpr unsigned kTagValueBytes = 4;

/// The thousandths of a degree the firmware counts in, for one degree: `1000.0`.
constexpr double kMilliDegreesPerDegree = 1000.0;

/// The firmware's tag that runs a `vcgencmd` command and answers its text: `0x00030080`, `GET_GENCMD_RESULT` in Raspberry Pi's `vcgencmd.c` (raspberrypi/utils). Circle names no such tag.
constexpr u32 kTagGencmdResult = 0x00030080;

/// The bytes of the command and of the answer that comes back in their place: `1024`, room for every channel `pmic_read_adc` lists where it does not recognize the one asked for. A longer answer is cut short to this, as the firmware's mailbox interface does with any buffer too small.
constexpr std::size_t kGencmdTextBytes = 1024;

/// The bytes of the request's value the firmware is told of: `0`, as `vcgencmd` sends it; the firmware reads the command up to its terminating zero.
constexpr unsigned kGencmdRequestBytes = 0;

/// The firmware's error word for a command it ran: `0`. A Pi 4 answers `pmic_read_adc` with another.
constexpr u32 kGencmdSucceeded = 0;

/// The tag `kTagGencmdResult` with its value, laid out as `vcgencmd` lays it out: the error word, then the command, which the answer replaces.
struct TPropertyTagGencmd {
  TPropertyTag Tag;                         ///< The tag's header, which `CBcmPropertyTags::GetTag()` fills.
  u32 nError;                               ///< The firmware's error word; `kGencmdSucceeded` for a command it ran.
  std::array<char, kGencmdTextBytes> Text;  ///< The command, terminated by a zero, and afterwards the answer.
} PACKED;

// The admin's readings hold every core of the Pi, so `Cores()` leaves none out.
static_assert(kPiCores <= admin::kCoresMax, "the admin's readings hold every core Circle starts");

/**
 * @brief Ticks of the system clock as seconds.
 * @param ticks The ticks.
 * @return The seconds, with a fraction.
 */
double TicksToSeconds(std::uint64_t ticks) { return Seconds(ClockTicks{ticks}); }

}  // namespace

prvsly_board PiBoardSource::Board() const { return prvsly_which_board(); }

std::optional<std::uint32_t> PiBoardSource::ArmMegahertz() const {
  CCPUThrottle *throttle = CCPUThrottle::Get();
  if (throttle == nullptr) {
    return std::nullopt;
  }
  // Circle answers 0 Hz where the firmware does not answer.
  const unsigned megahertz = throttle->GetClockRate() / kHzPerMHz;
  if (megahertz == 0) {
    return std::nullopt;
  }
  return megahertz;
}

std::optional<double> PiBoardSource::TemperatureCelsius() const {
  CBcmPropertyTags tags;
  TPropertyTagTemperature tag{};
  tag.nTemperatureId = TEMPERATURE_ID;
  if (!tags.GetTag(PROPTAG_GET_TEMPERATURE, &tag, sizeof tag, kTagValueBytes)) {
    return std::nullopt;
  }
  return static_cast<double>(tag.nValue) / kMilliDegreesPerDegree;
}

std::optional<std::uint32_t> PiBoardSource::Throttled() const {
  CBcmPropertyTags tags;
  TPropertyTagSimple tag{};
  if (!tags.GetTag(PROPTAG_GET_THROTTLED, &tag, sizeof tag, kTagValueBytes)) {
    return std::nullopt;
  }
  // The tag is packed, so the word is copied out before it is bound to the optional.
  const std::uint32_t bits = tag.nValue;
  return bits;
}

std::optional<double> PiBoardSource::SupplyVolts() const {
  CBcmPropertyTags tags;
  TPropertyTagGencmd tag{};
  static_assert(admin::kSupplyVoltageCommand.size() < kGencmdTextBytes, "the command and its terminating zero fit the tag");
  std::copy(admin::kSupplyVoltageCommand.begin(), admin::kSupplyVoltageCommand.end(), tag.Text.begin());
  if (!tags.GetTag(kTagGencmdResult, &tag, sizeof tag, kGencmdRequestBytes) || tag.nError != kGencmdSucceeded) {
    return std::nullopt;
  }
  // The answer ends at its terminating zero, or at the end of the text where the firmware cut it short.
  const auto end = std::find(tag.Text.cbegin(), tag.Text.cend(), '\0');
  return admin::SupplyVoltsFromAnswer(std::string_view(tag.Text.data(), static_cast<std::size_t>(end - tag.Text.cbegin())));
}

std::optional<admin::MemoryReading> PiBoardSource::Memory() const {
  const CMemorySystem *memory = CMemorySystem::Get();
  if (memory == nullptr) {
    return std::nullopt;
  }
  return admin::MemoryReading{.total_mb = WholeMegabytes(memory->GetMemSize()), .available_mb = WholeMegabytes(memory->GetHeapFreeSpace(HEAP_ANY))};
}

std::optional<admin::DiskReading> PiBoardSource::Disk() const {
  card::Space space;
  if (card::FreeSpace(space) != card::Result::Ok) {
    return std::nullopt;
  }
  return admin::DiskReading{.total_mb = WholeMegabytes(space.total_kb * kBytesPerKilobyte), .free_mb = WholeMegabytes(space.free_kb * kBytesPerKilobyte)};
}

std::size_t PiBoardSource::Cores(std::span<admin::CoreTime> out) const {
  const std::uint64_t now = ClockNowCount();
  const std::size_t count = std::min(out.size(), kPiCores);
  for (std::size_t core = 0; core < count; ++core) {
    At(out, core) = {.busy_seconds = TicksToSeconds(m_pMeters->BusyAt(core, now)), .total_seconds = TicksToSeconds(now)};
  }
  return count;
}

std::optional<admin::EmulatorReading> PiBoardSource::Emulator() const {
  const std::optional<EmulatorTicks> cost = m_pMeters->Emulator(ClockNowCount());
  if (!cost) {
    return std::nullopt;
  }
  const unsigned ram_mb = prvsly_next_ram_megabytes();
  return admin::EmulatorReading{.busy_seconds = TicksToSeconds(cost->busy),
                                .uptime_seconds = static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::seconds>(ClockTicks{cost->uptime}).count()),
                                .memory_mb = ram_mb > 0 ? std::optional<std::uint32_t>{ram_mb} : std::nullopt};
}

std::optional<SoundState> PiBoardSource::Sound() const { return m_pSound->State(); }

}  // namespace prvsly
