/**
 * @file live_readings.hpp
 * @brief The Pi readings the F12 Info panel shows, sampled and formatted.
 *
 * One `LiveReadings` keeps the last texts and the sampling history. `Update()`
 * reads at most once every `kLiveReadingSeconds`, so the load average and the
 * per-core figures compare real intervals rather than cumulative counters.
 * A value the board cannot read is `"n/a"`. Beside the texts it keeps each
 * core's share and the load's last `kit::kChartColumns` samples, which the
 * Info panel shows as lamps, as the admin's Activity window does.
 * `Revision()` changes only when a displayed text, a share or the load's
 * history changes, which lets the menu redraw only then.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_BOARD_LIVE_READINGS_HPP_
#define PRVSLY_INTERFACE_ADMIN_BOARD_LIVE_READINGS_HPP_

#include "core/memory/span_at.hpp"
#include "core/text/text_line.hpp"
#include "interface/admin-board/activity_sampler.hpp"
#include "interface/admin-board/board_source.hpp"
#include "interface/admin-board/load_average.hpp"

#include "prvsly_kit_meters.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace prvsly::f12 {

/// How often the board is read, in seconds: `0.5`, so the uptime, which counts
/// whole seconds, advances one second at a time in the Info panel.
inline constexpr double kLiveReadingSeconds = 0.5;

/**
 * @brief The twelve live readings in the Info panel.
 *
 * Each value is the index of its reading's text in `LiveReadings`, which `Update()` writes and `Text()` gives, and
 * `menu_front.cpp` pairs each with the Info panel's row that shows it. A reading the board cannot take reads `n/a`.
 */
enum class LiveId : std::uint8_t {
  ArmClock,     ///< The ARM clock, as `"1500 MHz"` (`admin::BoardSource::ArmMegahertz()`).
  Temperature,  ///< The board's temperature in degrees Celsius with one decimal (`admin::BoardSource::TemperatureCelsius()`).
  Power,        ///< The firmware's throttled bits (`admin::BoardSource::Throttled()`), as `0x` and eight hexadecimal digits.
  Memory,       ///< The memory free and in all, as `"<free> / <total> MB free"` (`admin::BoardSource::Memory()`).
  Card,         ///< The card's space, as `"<free> / <total> MB free, <used> % used"` (`admin::BoardSource::Disk()`).
  Uptime,       ///< How long the board has run, as `"2d 04:03:05"`, or `"04:03:05"` below a day.
  Load,         ///< The one-, five- and fifteen-minute load averages with two decimals, as `"<one> / <five> / <fifteen>"` (`admin::LoadAverage`).
  Core0,        ///< Core 0's share of the last interval as a whole percent (`admin::ActivitySampler::Cores()`), `n/a` where that gives none. `Core1` to `Core3` follow it, as `Update()` counts the cores from its value.
  Core1,        ///< Core 1's share, as `Core0`'s, and `n/a` where the board reports fewer than two cores.
  Core2,        ///< Core 2's share, as `Core0`'s, and `n/a` where the board reports fewer than three cores.
  Core3,        ///< Core 3's share, as `Core0`'s, and `n/a` where the board reports fewer than four cores.
  Emulator,     ///< The emulator's CPU share as a whole percent and its memory, as `"<share> %, <megabytes> MB"`, either part `n/a` where it cannot be read (`admin::ActivitySampler::Emulator()`). The last value, so `kLiveReadings` counts from it.
};

/// How many live readings there are: `12`.
inline constexpr std::size_t kLiveReadings = static_cast<std::size_t>(LiveId::Emulator) + 1;

/// How many of the load's samples are kept: `kit::kChartColumns`, one for each
/// column of the chart the Info panel shows them in.
inline constexpr std::size_t kLoadColumns = static_cast<std::size_t>(kit::kChartColumns);

/** @brief The live readings of one board and their sampling history. */
class LiveReadings {
public:
  /**
   * @brief Starts with a board.
   * @param board The board to read; it outlives this object.
   */
  explicit LiveReadings(const admin::BoardSource &board) : m_pBoard(&board) {}

  /**
   * @brief Uses another board, as the kernel registers its real one at start.
   * @param board The board to read from the next update.
   */
  void SetSource(const admin::BoardSource &board) { m_pBoard = &board; }

  /**
   * @brief Whether new readings are due.
   * @param now The board's uptime in seconds on a clock that only goes forward.
   * @return `true` before the first update and once `kLiveReadingSeconds`
   *         have passed since the last one; `false` in between.
   */
  [[nodiscard]] bool Due(double now) const { return m_NextUpdate <= 0.0 || now >= m_NextUpdate; }

  /**
   * @brief Takes new readings from the board when they are due (`Due()`), and nothing otherwise.
   * @param now The board's uptime in seconds on a clock that only goes forward.
   */
  void Update(double now);

  /**
   * @brief One reading's text.
   * @param id The reading.
   * @return Its text, valid until the next update.
   */
  [[nodiscard]] const TextLine &Text(LiveId id) const { return At(std::span{m_Texts}, static_cast<std::size_t>(id)); }

  /**
   * @brief How many displayed changes have been made.
   * @return A number that increases only when one of the texts changes.
   */
  [[nodiscard]] std::uint32_t Revision() const { return m_nRevision; }

  /**
   * @brief One core's share of the last interval, which its row of lamps shows.
   * @param core The core, from `0` in the board's order; any.
   * @return From `0` to `1`; none before the second update, and for a core
   *         past those the board reports.
   */
  [[nodiscard]] std::optional<double> CoreShare(std::size_t core) const {
    return core < m_Shares.size() ? At(std::span{m_Shares}, core) : std::nullopt;
  }

  /**
   * @brief The load's samples, which its chart shows.
   * @return The one-minute figure taken every `admin::kLoadSampleSeconds`,
   *         `kLoadColumns` of them, the oldest first and the newest last;
   *         none where no sample was taken, so all none before the first
   *         update.
   */
  [[nodiscard]] std::span<const std::optional<double>, kLoadColumns> LoadHistory() const { return m_LoadHistory; }

  /**
   * @brief How many cores the load is read against, the chart's least top.
   * @return From `1` up; `0` while the load has no reading.
   */
  [[nodiscard]] std::size_t LoadCores() const { return m_nLoadCores; }

private:
  /**
   * @brief Replaces one text if it differs.
   * @param id The reading.
   * @param text Its new text.
   */
  void Put(LiveId id, const TextLine &text);

  /**
   * @brief Replaces one core's share if it differs.
   * @param core The core, from `0` to `admin::kCoresMax` less one.
   * @param share Its new share; none where the board gives none.
   */
  void PutShare(std::size_t core, std::optional<double> share);

  /**
   * @brief Adds the load's sample on the right of its history when one is
   *        due, every `admin::kLoadSampleSeconds`, and lets the oldest go.
   * @param now The board's uptime in seconds.
   * @param load The load; none where it has no reading, which adds a sample
   *        of none.
   */
  void PushLoad(double now, const std::optional<admin::LoadReading> &load);

  const admin::BoardSource *m_pBoard;               ///< The board to read; never null.
  double m_NextUpdate = 0.0;                        ///< When the next readings are due, in seconds.
  admin::LoadAverage m_Load;                        ///< The one-, five- and fifteen-minute history.
  admin::ActivitySampler m_Sampler;                 ///< The per-core and emulator comparisons.
  std::array<TextLine, kLiveReadings> m_Texts{};    ///< The current texts; empty before the first update.
  std::uint32_t m_nRevision = 0;                    ///< How many texts, shares and load samples have changed; `0` at the start.
  std::array<std::optional<double>, admin::kCoresMax> m_Shares{};  ///< Each core's share, from `0` to `1`; none at the start.
  std::array<std::optional<double>, kLoadColumns> m_LoadHistory{};  ///< The load's samples, oldest first; none at the start.
  double m_NextLoadPush = 0.0;                      ///< When the next load sample is due, in seconds; `0`, at once, at the start.
  std::size_t m_nLoadCores = 0;                     ///< The cores the load is read against; `0` at the start.
};

/**
 * @brief Registers the real board for the global F12 readings.
 * @param board The board to read from the next update; it outlives the readings.
 */
void SetLiveBoardSource(const admin::BoardSource &board);

/**
 * @brief Updates the global F12 readings if they are due.
 *
 * The emulator's core calls it, once a second from `machine::Tick()` and
 * every round of the Control Board's loop, so the board registered with
 * `SetLiveBoardSource()` answers without waiting: on the Pi an
 * `admin::CachedBoard` that the card core keeps current.
 *
 * @param now The board's uptime in seconds.
 */
void UpdateLiveReadings(double now);

/**
 * @brief The global readings' current revision.
 * @return A number that increases whenever a displayed text changes.
 */
[[nodiscard]] std::uint32_t LiveReadingsRevision();

/**
 * @brief One of the global readings.
 * @param id The reading.
 * @return Its text, valid until the next update.
 */
[[nodiscard]] const TextLine &LiveReadingText(LiveId id);

/**
 * @brief One core's share in the global readings (`LiveReadings::CoreShare()`).
 * @param core The core, from `0`; any.
 * @return From `0` to `1`; none where there is none.
 */
[[nodiscard]] std::optional<double> LiveCoreShare(std::size_t core);

/**
 * @brief The load's samples in the global readings (`LiveReadings::LoadHistory()`).
 * @return Them, the oldest first, valid until the next update.
 */
[[nodiscard]] std::span<const std::optional<double>, kLoadColumns> LiveLoadHistory();

/**
 * @brief The cores the global load is read against (`LiveReadings::LoadCores()`).
 * @return From `1` up; `0` while the load has no reading.
 */
[[nodiscard]] std::size_t LiveLoadCores();

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_ADMIN_BOARD_LIVE_READINGS_HPP_
