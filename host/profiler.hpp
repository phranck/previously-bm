/**
 * @file profiler.hpp
 * @brief What measured code tells a test build's profiler: the steps it marks, and where an emulated CPU is.
 *
 * A test build of the Pi's kernel (`PRVSLY_TEST_API=1`) records where each core spends its time
 * (`boards/raspberry-pi/profiler/sampler.hpp`). Code whose step is to show in a recording puts a `Step` around
 * it, and the emulator names the function that reads an emulated CPU's program counter, on the core that runs
 * that CPU. No other build has a profiler: there the calls below are empty and compile to nothing, so a card's
 * kernel and the desktop simulator hold no code of it.
 *
 * This header is C++, for the kernel's and the emulator's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_HOST_PROFILER_HPP_
#define PRVSLY_HOST_PROFILER_HPP_

#include "core/profiler/recording.hpp"
#include "core/profiler/records.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

// `PRVSLY_TEST_API` comes from `build/<board>/prvsly_test_api.h` in a kernel's build
// (`scripts/build/kernel.mk`) and from the compiler's command line in the desktop simulator's
// (`scripts/build/desktop.mk`). A build with neither, as a host test is, has no profiler.
#ifndef PRVSLY_TEST_API
#if __has_include("prvsly_test_api.h")
#include "prvsly_test_api.h"
#endif
#endif

namespace prvsly::profiler {

#if defined(PRVSLY_TEST_API) && PRVSLY_TEST_API
/// Whether this build has the profiler: `true` in a test build of the Pi's kernel, where `WriteMark()` and
/// `RegisterGuestPc()` are defined.
inline constexpr bool kBuilt = true;
#else
/// Whether this build has the profiler: `false` in every build but a test build of the Pi's kernel, so the calls
/// below do nothing.
inline constexpr bool kBuilt = false;
#endif

/** @brief The steps a recording shows. A mark holds its step's value, which is the index of its name in `kMarkNames`. */
enum class Mark : std::uint8_t {
  /// The emulator shows one frame of the NeXT's picture. Lane `0`.
  NextFrame = 0,
  /// The admin answers one request, from the request received whole to its answer sent, which for an event stream
  /// is its head. The lane is the connection's slot.
  AdminRequest = 1,
  /// Previous writes and flushes one file operation, whether it succeeds or fails. Lane `0`.
  FileWrite = 2,
  /// The front end flushes and synchronizes the NeXT's files after they were written. Lane `0`.
  FileSync = 3,
  /// Previous writes one SCSI block to its image, whether it succeeds or fails. Lane `0`.
  ScsiWrite = 4,
  /// The sound's worker writes one piece to Circle's output device. Lane `0`.
  SoundWrite = 5,
  /// Previous reads one file operation from a disk image, whether it succeeds or fails. Lane `0`.
  FileRead = 6,
  /// The front end looks at the NeXT's picture for what NeXTSTEP shows, once a second while the NeXT runs. Lane `0`.
  ScreenLook = 7,
};

/// The steps' names, in the order of their values, as a recording's header lists them.
inline constexpr std::array<std::string_view, 8> kMarkNames = {"NeXT frame", "Admin request", "File write", "File sync",
                                                               "SCSI write", "Sound write",   "File read",  "Screen look"};
static_assert(static_cast<std::size_t>(Mark::ScreenLook) + 1 == kMarkNames.size(), "every step has its name");

/**
 * @brief A function that reads an emulated CPU's program counter.
 *
 * The profiler calls it in the sampling interrupt of the core that runs the CPU, which comes between any two
 * instructions of that core. So it only reads, takes no lock, and may read a value the CPU is changing.
 *
 * @param context What `SetGuestPc()` was given with the function.
 * @return The program counter.
 */
using GuestPc = std::uint32_t (*)(const void *context);

/**
 * @brief Writes a mark into the calling core's records if that core records; the profiler's own.
 *
 * Only a build with the profiler defines it (`kBuilt`), and nothing else calls it.
 *
 * @param kind `RecordKind::MarkBegin` or `RecordKind::MarkEnd`.
 * @param mark The step.
 * @param lane The lane the step runs in.
 */
void WriteMark(RecordKind kind, Mark mark, std::uint8_t lane);

/**
 * @brief Takes the function that reads the program counter of the CPU the calling core emulates; the profiler's
 *        own.
 *
 * Only a build with the profiler defines it (`kBuilt`), and nothing else calls it.
 *
 * @param cpu The CPU.
 * @param pc The function, or `nullptr` while the CPU does not run.
 * @param context What the function is given.
 */
void RegisterGuestPc(GuestCpu cpu, GuestPc pc, const void *context);

/**
 * @brief A step begins on the calling core; any core, outside an interrupt.
 *
 * Costs one call and one test while no recording runs. A step is a frame, a request, a file operation or a sound write, never an
 * instruction of an emulated CPU.
 *
 * @param mark The step.
 * @param lane The lane it runs in: `0` where steps of its kind never overlap, and otherwise a number that no
 *        other step of its kind has while this one runs, so its end finds this begin.
 */
inline void MarkBegin(Mark mark, std::uint8_t lane) {
  if constexpr (kBuilt) {
    WriteMark(RecordKind::MarkBegin, mark, lane);
  }
}

/**
 * @brief The step that began ends; the core that began it, outside an interrupt.
 * @param mark The step.
 * @param lane The lane `MarkBegin()` was given.
 */
inline void MarkEnd(Mark mark, std::uint8_t lane) {
  if constexpr (kBuilt) {
    WriteMark(RecordKind::MarkEnd, mark, lane);
  }
}

/**
 * @brief Names the function that reads the program counter of the CPU the calling core emulates; that core.
 *
 * From then on each of the core's samples holds what the function returns, and the recording's header names the
 * CPU for the core.
 *
 * @param cpu The CPU, `GuestCpu::M68k` or `GuestCpu::I860`.
 * @param pc The function; `nullptr` once the CPU no longer runs, and the samples hold `0` from then on.
 * @param context What the function is given; it stays valid until another call replaces it.
 */
inline void SetGuestPc(GuestCpu cpu, GuestPc pc, const void *context) {
  if constexpr (kBuilt) {
    RegisterGuestPc(cpu, pc, context);
  }
}

/** @brief A step that lasts as long as this object: it begins where the object is made and ends where it goes. */
class Step {
public:
  /**
   * @brief The step begins.
   * @param mark The step.
   * @param lane The lane it runs in, as `MarkBegin()` takes it; `0` by default.
   */
  explicit Step(Mark mark, std::uint8_t lane = 0) : m_Mark(mark), m_Lane(lane) { MarkBegin(mark, lane); }
  Step(const Step &) = delete;
  Step &operator=(const Step &) = delete;
  Step(Step &&) = delete;
  Step &operator=(Step &&) = delete;

  /** @brief The step ends. */
  ~Step() { MarkEnd(m_Mark, m_Lane); }

private:
  Mark m_Mark;          ///< The step, from the constructor.
  std::uint8_t m_Lane;  ///< Its lane, from the constructor.
};

}  // namespace prvsly::profiler

#endif  // PRVSLY_HOST_PROFILER_HPP_
