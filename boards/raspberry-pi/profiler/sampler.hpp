/**
 * @file sampler.hpp
 * @brief The profiler of a test build on the Pi: every core records where it is, at the pace of its own timer.
 *
 * While a recording runs, each core's virtual timer interrupts it once every period. The handler writes a sample
 * into the core's own ring (`core/profiler/ring.hpp`): the time, the program counter and the link register the
 * interrupt found, the return addresses along the interrupted stack's frame records
 * (`core/profiler/frame_walk.hpp`), and the program counter of the CPU the core emulates
 * (`host/profiler.hpp`). The marks of `host/profiler.hpp` go into the same ring, with the core's interrupts
 * masked, so a sample never lands inside a mark.
 *
 * No core writes what another core writes. A start and a stop reach every other core with an inter-processor
 * interrupt, and each core empties its ring, arms or stops its timer and sets its own flag itself. A stop returns
 * once every core has answered, so whoever reads the rings afterwards reads memory that no longer changes.
 *
 * While no recording runs, no timer runs and no interrupt comes. Circle's own timer is the physical one, on core
 * 0 alone (`lib/timer.cpp`), and stays as it is.
 *
 * Only a test build has this module (`PRVSLY_TEST_API=1`), so a card's kernel holds none of it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_PROFILER_SAMPLER_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_PROFILER_SAMPLER_HPP_

#include "core/profiler/recording.hpp"
#include "core/profiler/ring.hpp"

#include <circle/interrupt.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::profiler {

/** @brief Where the profiler's recording stands. */
enum class State : std::uint8_t {
  None = 0,       ///< No recording was started since the Pi started.
  Recording = 1,  ///< A recording runs.
  Stopped = 2,    ///< A recording was stopped, and its rings can be read until the next start.
};

/** @brief What a start did. */
enum class StartResult : std::uint8_t {
  Started = 0,     ///< Every core records, from an empty ring.
  Recording = 1,   ///< A recording runs already and goes on as it was.
  BadPeriod = 2,   ///< The period lies outside `kPeriodMinUs` to `kPeriodMaxUs`, and nothing changed.
  NoMemory = 3,    ///< The heap has no room for the cores' rings, and nothing changed.
  CoreSilent = 4,  ///< A core did not answer within a tenth of a second. The recording counts as running.
};

/** @brief What a stop did. */
enum class StopResult : std::uint8_t {
  Stopped = 0,       ///< No core writes any more, and the rings can be read.
  NotRecording = 1,  ///< No recording ran.
  CoreSilent = 2,    ///< A core did not answer within a tenth of a second. The recording counts as running.
};

/**
 * @brief Connects the handler of the virtual timer's interrupt and enables the interrupt on the calling core;
 *        core 0, once Circle's interrupts are started and before the other cores are.
 * @param interrupts Circle's interrupt system.
 */
void Connect(CInterruptSystem &interrupts);

/**
 * @brief Enables the virtual timer's interrupt on the calling core; each core but core 0, once, as it starts.
 *
 * The interrupt is private to a core, and so is its enable bit in the interrupt controller. The core's timer stays
 * off until a recording starts.
 */
void EnableOnThisCore();

/**
 * @brief Takes the inter-processor interrupt of a start or a stop; any core, in that interrupt.
 * @param ipi The interrupt's number, as Circle's `CMultiCoreSupport::IPIHandler()` gets it.
 * @return `true` if it was the profiler's, and the core has done what the start or the stop asked; `false` for
 *         any other, which is the caller's.
 */
bool HandleIpi(unsigned ipi);

/**
 * @brief Starts a recording on every core; the admin's task, which alone calls this and `Stop()`.
 *
 * The first start takes the cores' rings from the heap, 4 MiB each, and the kernel keeps them.
 *
 * @param period_us The time between two samples of a core, in microseconds, `kPeriodMinUs` to `kPeriodMaxUs`.
 * @return What it did.
 */
StartResult Start(std::uint32_t period_us);

/**
 * @brief Stops the recording on every core and waits for their answers; the admin's task.
 * @return What it did.
 */
StopResult Stop();

/**
 * @brief Where the recording stands; the admin's task.
 * @return `State::Recording` from a start that was not refused until a stop that every core answered,
 *         `State::Stopped` from then until the next start, and `State::None` before the first start.
 */
State Now();

/**
 * @brief How far back a stopped recording reaches; the admin's task, while no recording runs.
 * @return The clock's counts from the oldest record any core holds to the stop; `0` where no core holds one.
 */
std::uint64_t HeldTicks();

/**
 * @brief The period of the latest recording; the admin's task.
 * @return The time between two samples of a core, in microseconds; `0` before the first start.
 */
std::uint32_t PeriodUs();

/**
 * @brief The clock of the records' times; any core.
 * @return How many counts a second the virtual counter makes (`CNTFRQ_EL0`).
 */
std::uint64_t ClockHz();

/**
 * @brief What a recording's header says of one core; the admin's task, while no recording runs.
 * @param core The core, below `kPiCores`.
 * @return Its figures: the words it wrote, the records it gave up, the words its ring holds and the CPU it
 *         emulates.
 */
CoreFigures Figures(std::size_t core);

/**
 * @brief The records one core's ring holds; the admin's task, while no recording runs.
 * @param core The core, below `kPiCores`.
 * @return The two runs of `Ring::Held()`, which stay as they are until the next start.
 */
std::array<std::span<const std::uint32_t>, kHeldRuns> Held(std::size_t core);

}  // namespace prvsly::profiler

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_PROFILER_SAMPLER_HPP_
