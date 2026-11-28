/**
 * @file cached_board.hpp
 * @brief A board whose slow readings one core takes and every other core reads
 *        from the last take, so no reader waits for the firmware or the card.
 *
 * The Pi's board asks the firmware's mailbox for the ARM clock, the
 * temperature and the power bits, and FatFs for the card's free space, which
 * waits for the card's volume while another core uses the card. The F12
 * menu's live readings are taken on core 1, the emulator's core, and those
 * waits stalled the NeXT's picture. A `CachedBoard` gives those four readings
 * from the last `Take()` instead, which the Pi's card core makes once they are
 * due (`EmulatorCores::Run()` in `boards/raspberry-pi/kernel/pi_kernel.cpp`).
 * Its other readings are quick, and it gives them from the real board as they
 * are.
 *
 * One core takes: the last take is a `Seqlock`, which has one publisher. Any
 * core reads, and a read only loads, so a core polling `Due()` between its
 * waits for an event is not woken by it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_BOARD_CACHED_BOARD_HPP_
#define PRVSLY_INTERFACE_ADMIN_BOARD_CACHED_BOARD_HPP_

#include "core/concurrency/seqlock.hpp"
#include "core/sound/sound_state.hpp"
#include "interface/admin-board/board_source.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace prvsly::admin {

/** @brief A board whose ARM clock, temperature, power bits and card come from the last take. */
class CachedBoard final : public BoardSource {
public:
  /**
   * @brief Starts with no take, so the first one is due at once.
   * @param board The real board, which `Take()` asks and the quick readings come from; it outlives this object.
   * @param every_seconds How long a take stays current, in seconds above `0`: `Due()` is `true` again this long after a take.
   */
  CachedBoard(const BoardSource &board, double every_seconds) : m_pBoard(&board), m_EverySeconds(every_seconds) {}

  /**
   * @brief Whether a take is due: any core, with loads only.
   * @param now Seconds on a clock that only goes forward, the same clock `Take()` is given.
   * @return `true` before the first take and from `every_seconds` after the last one; `false` in between.
   */
  [[nodiscard]] bool Due(double now) const;

  /**
   * @brief Asks the real board for the slow readings and makes them the ones this board gives: the taking core only.
   *
   * It waits as long as the real board does, for the firmware and for the card's volume.
   *
   * @param now Seconds on the clock `Due()` is given; the next take is due `every_seconds` after it.
   */
  void Take(double now);

  /**
   * @brief Which board this is.
   * @return The real board's answer.
   */
  [[nodiscard]] prvsly_board Board() const override { return m_pBoard->Board(); }

  /**
   * @brief The ARM's clock at the last take.
   * @return The real board's answer then; none before the first take.
   */
  [[nodiscard]] std::optional<std::uint32_t> ArmMegahertz() const override;

  /**
   * @brief The chip's temperature at the last take.
   * @return The real board's answer then; none before the first take.
   */
  [[nodiscard]] std::optional<double> TemperatureCelsius() const override;

  /**
   * @brief The power and heat bits at the last take.
   * @return The real board's answer then; none before the first take.
   */
  [[nodiscard]] std::optional<std::uint32_t> Throttled() const override;

  /**
   * @brief The supply voltage.
   * @return The real board's answer now.
   */
  [[nodiscard]] std::optional<double> SupplyVolts() const override { return m_pBoard->SupplyVolts(); }

  /**
   * @brief The memory.
   * @return The real board's answer now.
   */
  [[nodiscard]] std::optional<MemoryReading> Memory() const override { return m_pBoard->Memory(); }

  /**
   * @brief The card at the last take.
   * @return The real board's answer then; none before the first take.
   */
  [[nodiscard]] std::optional<DiskReading> Disk() const override;

  /**
   * @brief The cores.
   * @param out Where they go.
   * @return The real board's answer now.
   */
  [[nodiscard]] std::size_t Cores(std::span<CoreTime> out) const override { return m_pBoard->Cores(out); }

  /**
   * @brief The emulator.
   * @return The real board's answer now.
   */
  [[nodiscard]] std::optional<EmulatorReading> Emulator() const override { return m_pBoard->Emulator(); }

  /**
   * @brief The sound output playing.
   * @return The real board's answer now.
   */
  [[nodiscard]] std::optional<SoundState> Sound() const override { return m_pBoard->Sound(); }

private:
  /// The slow readings of one take, each none where the real board could not take it.
  struct SlowReadings {
    std::optional<std::uint32_t> arm_megahertz;  ///< The ARM's clock in megahertz; none by default.
    std::optional<double> temperature_celsius;   ///< The chip's temperature in degrees Celsius; none by default.
    std::optional<std::uint32_t> throttled;      ///< The firmware's power and heat bits; none by default.
    std::optional<DiskReading> disk;             ///< The card's size and what is free; none by default.
  };

  /**
   * @brief The last take.
   * @return Its readings; all none before the first take.
   */
  [[nodiscard]] SlowReadings Last() const;

  /// The time before which no take is due: `0`, so the first take is due at any time on the clock.
  static constexpr double kNoTakeYet = 0.0;

  const BoardSource *m_pBoard;                ///< The real board; never null.
  double m_EverySeconds;                      ///< How long a take stays current, in seconds; never changes.
  Seqlock<SlowReadings> m_Last;               ///< The last take, which `Take()` publishes; none before the first.
  std::atomic<double> m_NextTake{kNoTakeYet}; ///< When the next take is due, in seconds; `kNoTakeYet` before the first, written by the taking core only.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_BOARD_CACHED_BOARD_HPP_
