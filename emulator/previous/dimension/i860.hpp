/**
 * @file i860.hpp
 * @brief Previous's board-facing adapter around the standalone NeXTdimension i860.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_DIMENSION_I860_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_DIMENSION_I860_HPP_

#include "emulator/dimension/i860.hpp"
#include "emulator/previous/dimension/i860cfg.h"

#include <host.h>

class NextDimension;

/** @brief The signature Previous uses for one m68k-timed i860 run. */
extern "C" {
typedef void (*i860_run_func)(int);
/** @brief The active board's run function, or a no-op without a board. */
extern i860_run_func i860_Run;
}

/** @brief The NeXTdimension callbacks as an `NdI860` bus. */
class BoardBus final : public prvsly::dimension::NdI860::Bus {
public:
  /** @brief Gives the bus its board. @param nd The board, which outlives the bus. */
  explicit BoardBus(NextDimension *nd) : m_Nd(nd) {}

  std::uint8_t Read8(std::uint32_t address, bool big_endian) override;
  std::uint16_t Read16(std::uint32_t address, bool big_endian) override;
  std::uint32_t Read32(std::uint32_t address, bool big_endian) override;
  std::array<std::uint32_t, 2> Read64(std::uint32_t address, bool big_endian) override;
  std::array<std::uint32_t, 4> Read128(std::uint32_t address, bool big_endian) override;
  void Write8(std::uint32_t address, std::uint8_t value, bool big_endian) override;
  void Write16(std::uint32_t address, std::uint16_t value, bool big_endian) override;
  void Write32(std::uint32_t address, std::uint32_t value, bool big_endian) override;
  void Write64(std::uint32_t address, const std::array<std::uint32_t, 2> &value, bool big_endian) override;
  void Write128(std::uint32_t address, const std::array<std::uint32_t, 4> &value, bool big_endian) override;
  std::uint32_t ReadCs8(std::uint32_t address) override;

private:
  NextDimension *m_Nd;  ///< The board whose callbacks serve the bus.
};

/** @brief The `i860_cpu_device` Previous's NeXTdimension expects. */
class i860_cpu_device {
public:
  /** @brief Constructs the board's CPU adapter. @param nd The board, which outlives the adapter. */
  explicit i860_cpu_device(NextDimension *nd);
  i860_cpu_device(const i860_cpu_device &) = delete;
  i860_cpu_device &operator=(const i860_cpu_device &) = delete;
  i860_cpu_device(i860_cpu_device &&) = delete;
  i860_cpu_device &operator=(i860_cpu_device &&) = delete;
  /** @brief Stops the adapter and detaches its synchronous run function. */
  ~i860_cpu_device();

  /** @brief Resets the core after the board's memory exists. */
  void init();
  /** @brief Stops execution and detaches the run function. */
  void uninit();
  /** @brief Selects synchronous execution for this board. */
  void set_run_func();
  /** @brief Pauses or resumes the core. @param pause Whether to pause. */
  void pause(bool pause);
  /** @brief Applies reset, interrupt and debugger messages. @param msg The message bits. @return Whether execution continues. */
  bool handle_msgs(int msg);
  /** @brief Supplies the optional performance report. @param realTime The real elapsed cycles, unused. @param hostTime The host elapsed cycles, unused. @return An empty report for now. */
  const char *reports(std::uint64_t realTime, std::uint64_t hostTime);

  atomic_int i860cycles{};  ///< Previous's worker budget, unused synchronously.  // NOLINT(cppcoreguidelines-non-private-member-variables-in-classes): Previous's VBL writer reads it

private:
  /** @brief Runs the active board for one scaled m68k slice. @param cycles The m68k cycles. */
  static void Run(int cycles);

  static i860_cpu_device *s_Active;  ///< The board selected by `set_run_func()`.
  NextDimension *m_Nd;                ///< The board that owns this adapter.
  BoardBus m_Bus;                     ///< The board's bus callbacks.
  prvsly::dimension::NdI860 m_Core;   ///< The independent synchronous i860 core.
};

#endif  // PRVSLY_EMULATOR_PREVIOUS_DIMENSION_I860_HPP_
