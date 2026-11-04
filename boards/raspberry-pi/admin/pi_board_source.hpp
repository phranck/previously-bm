/**
 * @file pi_board_source.hpp
 * @brief The Pi as the board under the admin: its firmware's temperature and power bits, its memory, its card, how busy its cores are and what the emulator costs.
 *
 * Every reading comes from the hardware when it is asked for: the firmware's
 * mailbox for the temperature and the power bits, Circle's memory system for
 * the memory, FatFs for the card, the cores' meters
 * (`core/idle/core_meters.hpp`), which the cores keep as they wait, and the
 * emulator for the NeXT's RAM (`emulator/previous/machine/next_machine.h`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_PI_BOARD_SOURCE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_PI_BOARD_SOURCE_HPP_

#include "core/idle/core_meters.hpp"
#include "interface/admin-board/board_source.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace prvsly {

/** @brief The Pi, as the admin reads its state. */
class PiBoardSource final : public admin::BoardSource {
public:
  /**
   * @brief A source over the cores' meters.
   * @param meters What the cores keep as they wait; it outlives the source.
   */
  explicit PiBoardSource(const CoreMeters &meters) : m_pMeters(&meters) {}

  /**
   * @brief Which board this is.
   * @return `prvsly_which_board()`: the Pi 4 B, the Pi 5, the Compute Module 4 or 5, or `PRVSLY_BOARD_OTHER`.
   */
  [[nodiscard]] prvsly_board Board() const override;

  /**
   * @brief The chip's temperature, from the firmware.
   * @return Degrees Celsius with the firmware's resolution of a thousandth; none if the firmware does not answer.
   */
  [[nodiscard]] std::optional<double> TemperatureCelsius() const override;

  /**
   * @brief What the firmware had to do about power and heat, from its mailbox.
   * @return The word of `PROPTAG_GET_THROTTLED`; none if the firmware does not answer.
   */
  [[nodiscard]] std::optional<std::uint32_t> Throttled() const override;

  /**
   * @brief The memory.
   * @return Circle's memory size and what is free of its heap, in megabytes; the heap is what new allocations are taken from.
   */
  [[nodiscard]] std::optional<admin::MemoryReading> Memory() const override;

  /**
   * @brief The card.
   * @return Its size and its free space as FatFs counts them, in megabytes; none if FatFs cannot count.
   */
  [[nodiscard]] std::optional<admin::DiskReading> Disk() const override;

  /**
   * @brief How long each core has existed and been busy.
   * @param out Where the cores go, core 0 first.
   * @return As many cores as @p out has room for, at most `kPiCores`.
   */
  [[nodiscard]] std::size_t Cores(std::span<admin::CoreTime> out) const override;

  /**
   * @brief What the emulator has cost.
   * @return The seconds core 1 was busy and the seconds since the emulator began; none before it begins. Its memory is the NeXT's RAM Previous allocated, in megabytes (`prvsly_next_ram_megabytes()`), without the video memory and the ROM; none while Previous holds none.
   */
  [[nodiscard]] std::optional<admin::EmulatorReading> Emulator() const override;

private:
  const CoreMeters *m_pMeters;  ///< What the cores keep as they wait; never null.
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_PI_BOARD_SOURCE_HPP_
