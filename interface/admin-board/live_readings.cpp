/**
 * @file live_readings.cpp
 * @brief The Pi readings the F12 Info panel shows: see `live_readings.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-board/live_readings.hpp"

#include "host/system.h"
#include "interface/admin-board/fixed_board.hpp"

#include <algorithm>
#include <cstdint>
#include <string_view>

namespace prvsly::f12 {

namespace {

/// What a reading the board cannot take says: `"n/a"`, never a wrong number.
constexpr std::string_view kUnavailable = "n/a";
/// The decimals of a temperature: `1`.
constexpr unsigned kTemperatureDecimals = 1;
/// The decimals of a load figure: `2`.
constexpr unsigned kLoadDecimals = 2;
/// The decimals of a core's or the emulator's share: `0`.
constexpr unsigned kShareDecimals = 0;
/// One minute in seconds: `60`.
constexpr std::uint64_t kMinuteSeconds = 60;
/// One hour in seconds: `3600`.
constexpr std::uint64_t kHourSeconds = 60 * kMinuteSeconds;
/// One day in seconds: `86400`.
constexpr std::uint64_t kDaySeconds = 24 * kHourSeconds;
/// One whole, as a percentage: `100`.
constexpr std::uint32_t kPercent = 100;
/// The base of the two decimal digits in an uptime: `10`.
constexpr std::uint64_t kDecimalBase = 10;
/// The hexadecimal digits in the firmware's raw power bits: `8`.
constexpr unsigned kPowerDigits = 8;

/**
 * @brief Makes a line from typed parts.
 * @tparam Fill A function that appends the parts.
 * @param fill The parts.
 * @return The line.
 */
template <typename Fill>
TextLine Line(Fill fill) {
  TextLine line;
  fill(line);
  return line;
}

/**
 * @brief The text for a value the board cannot take.
 * @return `kUnavailable`, never a fabricated reading.
 */
TextLine Unavailable() { return Line([](TextLine &line) { line << kUnavailable; }); }

/**
 * @brief Appends two decimal digits, with a leading zero if needed.
 * @param line The line.
 * @param value The value, from 0 to 59.
 */
void TwoDigits(TextLine &line, std::uint64_t value) {
  if (value < kDecimalBase) {
    line << '0';
  }
  line << value;
}

/**
 * @brief Formats an uptime as days, hours, minutes and seconds.
 * @param seconds The seconds, from 0.
 * @return For example `2d 04:03:05` or `04:03:05`.
 */
TextLine UptimeText(std::uint64_t seconds) {
  const std::uint64_t days = seconds / kDaySeconds;
  const std::uint64_t hours = (seconds % kDaySeconds) / kHourSeconds;
  const std::uint64_t minutes = (seconds % kHourSeconds) / kMinuteSeconds;
  const std::uint64_t rest = seconds % kMinuteSeconds;
  return Line([&](TextLine &line) {
    if (days > 0) {
      line << days << "d ";
    }
    TwoDigits(line, hours);
    line << ':';
    TwoDigits(line, minutes);
    line << ':';
    TwoDigits(line, rest);
  });
}

/**
 * @brief The used share of a card, as the admin calculates it.
 * @param disk The card's total and free megabytes.
 * @return The used percentage, rounded to the nearest whole percent.
 */
std::uint32_t UsedPercent(const admin::DiskReading &disk) {
  if (disk.total_mb == 0) {
    return 0;
  }
  const std::uint64_t used = disk.free_mb >= disk.total_mb ? 0 : disk.total_mb - disk.free_mb;
  return static_cast<std::uint32_t>((used * kPercent + disk.total_mb / 2) / disk.total_mb);
}

}  // namespace

void LiveReadings::Put(LiveId id, const TextLine &text) {
  TextLine &current = At(std::span{m_Texts}, static_cast<std::size_t>(id));
  if (current.View() == text.View()) {
    return;
  }
  current = text;
  ++m_nRevision;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): seconds and megahertz are different units, and the API's order is intentional
void LiveReadings::Update(double now, unsigned arm_mhz) {
  if (!Due(now)) {
    return;
  }
  m_NextUpdate = now + kLiveReadingSeconds;
  const admin::BoardSource &board = *m_pBoard;
  m_Load.Update(now, board);
  const std::optional<admin::CoreShares> cores = m_Sampler.Cores(board, now);
  const std::optional<admin::EmulatorCost> emulator = m_Sampler.Emulator(board, now);

  Put(LiveId::ArmClock, arm_mhz == 0 ? Unavailable() : Line([&](TextLine &line) { line << arm_mhz << " MHz"; }));
  const std::optional<double> temperature = board.TemperatureCelsius();
  Put(LiveId::Temperature,
      temperature ? Line([&](TextLine &line) { line << Fixed{.value = *temperature, .decimals = kTemperatureDecimals} << " \xC2\xB0" << 'C'; })
                  : Unavailable());
  const std::optional<std::uint32_t> power = board.Throttled();
  Put(LiveId::Power, power ? Line([&](TextLine &line) { line << "0x" << Hex{.value = *power, .digits = kPowerDigits}; }) : Unavailable());
  const std::optional<admin::MemoryReading> memory = board.Memory();
  Put(LiveId::Memory, memory ? Line([&](TextLine &line) { line << memory->available_mb << " / " << memory->total_mb << " MB free"; })
                             : Unavailable());
  const std::optional<admin::DiskReading> card = board.Disk();
  Put(LiveId::Card, card ? Line([&](TextLine &line) {
        line << card->free_mb << " / " << card->total_mb << " MB free, " << UsedPercent(*card) << " % used";
      }) : Unavailable());
  Put(LiveId::Uptime, UptimeText(static_cast<std::uint64_t>(std::max(now, 0.0))));
  const std::optional<admin::LoadReading> load = m_Load.Reading();
  Put(LiveId::Load, load ? Line([&](TextLine &line) {
        line << Fixed{.value = load->one, .decimals = kLoadDecimals} << " / " << Fixed{.value = load->five, .decimals = kLoadDecimals} << " / "
             << Fixed{.value = load->fifteen, .decimals = kLoadDecimals};
      }) : Unavailable());
  for (std::size_t core = 0; core < admin::kCoresMax; ++core) {
    const LiveId id = static_cast<LiveId>(static_cast<std::size_t>(LiveId::Core0) + core);
    Put(id, cores && core < cores->count ? Line([&](TextLine &line) { line << Fixed{.value = cores->percent.at(core), .decimals = kShareDecimals} << " %"; })
                                         : Unavailable());
  }
  Put(LiveId::Emulator, emulator ? Line([&](TextLine &line) {
        if (emulator->cpu_percent) {
          line << Fixed{.value = *emulator->cpu_percent, .decimals = kShareDecimals} << " %";
        } else {
          line << kUnavailable;
        }
        line << ", ";
        if (emulator->memory_mb) {
          line << *emulator->memory_mb << " MB";
        } else {
          line << kUnavailable;
        }
      }) : Unavailable());
}

namespace {

/// The desktop's fixed board, whose missing values appear as `n/a`.
const admin::FixedBoard s_DesktopBoard;
/// The global readings, on the desktop until the Pi registers its source.
LiveReadings s_Readings{s_DesktopBoard};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables,bugprone-throwing-static-initialization,cert-err58-cpp): the one live sampling history

}  // namespace

void SetLiveBoardSource(const admin::BoardSource &board) { s_Readings.SetSource(board); }

void UpdateLiveReadings(double now) {
  // The F12 menu's loop calls this every round, and only a due reading needs the clock.
  if (!s_Readings.Due(now)) {
    return;
  }
  unsigned megahertz = 0;
  unsigned celsius = 0;
  prvsly_cpu_status(&megahertz, &celsius);
  s_Readings.Update(now, megahertz);
}

std::uint32_t LiveReadingsRevision() { return s_Readings.Revision(); }

const TextLine &LiveReadingText(LiveId id) { return s_Readings.Text(id); }

}  // namespace prvsly::f12
