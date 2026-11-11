/**
 * @file live_readings.hpp
 * @brief The Pi readings the F12 Info panel shows, sampled and formatted.
 *
 * One `LiveReadings` keeps the last texts and the sampling history. `Update()`
 * reads at most once every `kLiveReadingSeconds`, so the load average and the
 * per-core figures compare real intervals rather than cumulative counters.
 * A value the board cannot read is `"n/a"`. `Revision()` changes only when a
 * displayed text changes, which lets the menu redraw only then.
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

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::f12 {

/// How often the board is read, in seconds: `0.5`, so the uptime, which counts
/// whole seconds, advances one second at a time in the Info panel.
inline constexpr double kLiveReadingSeconds = 0.5;

/** @brief The twelve live readings in the Info panel. */
enum class LiveId : std::uint8_t {
  ArmClock,
  Temperature,
  Power,
  Memory,
  Card,
  Uptime,
  Load,
  Core0,
  Core1,
  Core2,
  Core3,
  Emulator,
};

/// How many live readings there are: `12`.
inline constexpr std::size_t kLiveReadings = static_cast<std::size_t>(LiveId::Emulator) + 1;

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
   * @brief Takes new readings when they are due (`Due()`), and nothing otherwise.
   * @param now The board's uptime in seconds on a clock that only goes forward.
   * @param arm_mhz The ARM clock in megahertz, `0` where it cannot be read.
   */
  void Update(double now, unsigned arm_mhz);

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

private:
  /**
   * @brief Replaces one text if it differs.
   * @param id The reading.
   * @param text Its new text.
   */
  void Put(LiveId id, const TextLine &text);

  const admin::BoardSource *m_pBoard;               ///< The board to read; never null.
  double m_NextUpdate = 0.0;                        ///< When the next readings are due, in seconds.
  admin::LoadAverage m_Load;                        ///< The one-, five- and fifteen-minute history.
  admin::ActivitySampler m_Sampler;                 ///< The per-core and emulator comparisons.
  std::array<TextLine, kLiveReadings> m_Texts{};    ///< The current texts; empty before the first update.
  std::uint32_t m_nRevision = 0;                    ///< How many texts have changed; `0` at the start.
};

/**
 * @brief Registers the real board for the global F12 readings.
 * @param board The board to read from the next update; it outlives the readings.
 */
void SetLiveBoardSource(const admin::BoardSource &board);

/**
 * @brief Updates the global F12 readings if they are due, and asks for the ARM
 *        clock (`prvsly_cpu_status()`) only then.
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

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_ADMIN_BOARD_LIVE_READINGS_HPP_
