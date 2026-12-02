/**
 * @file live_readings.cpp
 * @brief The Pi readings the F12 Info panel shows: see `live_readings.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-board/live_readings.hpp"

#include "interface/admin-board/fixed_board.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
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
/// The base of the two decimal digits in an uptime: `10`.
constexpr std::uint64_t kDecimalBase = 10;
/// The hexadecimal digits in the firmware's raw power bits: `8`.
constexpr unsigned kPowerDigits = 8;
/// A whole share in per cent: `100`, which a core's share is out of.
constexpr double kWholePercent = 100.0;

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

}  // namespace

void LiveReadings::Put(LiveId id, const TextLine &text) {
  TextLine &current = At(std::span{m_Texts}, static_cast<std::size_t>(id));
  if (current.View() == text.View()) {
    return;
  }
  current = text;
  ++m_nRevision;
}

void LiveReadings::PutShare(std::size_t core, std::optional<double> share) {
  std::optional<double> &current = At(std::span{m_Shares}, core);
  if (current == share) {
    return;
  }
  current = share;
  ++m_nRevision;
}

void LiveReadings::PushLoad(double now, const std::optional<admin::LoadReading> &load) {
  m_nLoadCores = load ? load->cores : 0;
  if (now < m_NextLoadPush) {
    return;
  }
  m_NextLoadPush = now + admin::kLoadSampleSeconds;
  std::shift_left(m_LoadHistory.begin(), m_LoadHistory.end(), 1);
  m_LoadHistory.back() = load ? std::optional<double>{load->one} : std::nullopt;
  ++m_nRevision;
}

void LiveReadings::Update(double now) {
  if (!Due(now)) {
    return;
  }
  m_NextUpdate = now + kLiveReadingSeconds;
  const admin::BoardSource &board = *m_pBoard;
  m_Load.Update(now, board);
  const std::optional<admin::CoreShares> cores = m_Sampler.Cores(board, now);
  const std::optional<admin::EmulatorCost> emulator = m_Sampler.Emulator(board, now);

  const std::optional<std::uint32_t> arm_mhz = board.ArmMegahertz();
  Put(LiveId::ArmClock, arm_mhz ? Line([&](TextLine &line) { line << *arm_mhz << " MHz"; }) : Unavailable());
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
        line << card->free_mb << " / " << card->total_mb << " MB free, " << admin::UsedPercent(*card) << " % used";
      }) : Unavailable());
  Put(LiveId::Uptime, UptimeText(static_cast<std::uint64_t>(std::max(now, 0.0))));
  const std::optional<admin::LoadReading> load = m_Load.Reading();
  Put(LiveId::Load, load ? Line([&](TextLine &line) {
        line << Fixed{.value = load->one, .decimals = kLoadDecimals} << " / " << Fixed{.value = load->five, .decimals = kLoadDecimals} << " / "
             << Fixed{.value = load->fifteen, .decimals = kLoadDecimals};
      }) : Unavailable());
  PushLoad(now, load);
  for (std::size_t core = 0; core < admin::kCoresMax; ++core) {
    PutShare(core, cores && core < cores->count ? std::optional<double>{cores->percent.at(core) / kWholePercent} : std::nullopt);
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

void UpdateLiveReadings(double now) { s_Readings.Update(now); }

std::uint32_t LiveReadingsRevision() { return s_Readings.Revision(); }

const TextLine &LiveReadingText(LiveId id) { return s_Readings.Text(id); }

std::optional<double> LiveCoreShare(std::size_t core) { return s_Readings.CoreShare(core); }

std::span<const std::optional<double>, kLoadColumns> LiveLoadHistory() { return s_Readings.LoadHistory(); }

std::size_t LiveLoadCores() { return s_Readings.LoadCores(); }

}  // namespace prvsly::f12
