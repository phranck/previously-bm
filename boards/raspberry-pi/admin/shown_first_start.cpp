/**
 * @file shown_first_start.cpp
 * @brief The first start as the Pi shows it: see `shown_first_start.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/shown_first_start.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace prvsly {

namespace {

/** @brief The first start's state, a word each. */
struct Shown {
  std::atomic<const admin::KnownSystem *> system{nullptr};                   ///< The system; `nullptr` at the start.
  std::atomic<admin::FirstStartPhase> phase{admin::FirstStartPhase::kNone};  ///< How far it is; `kNone` at the start.
  std::atomic<std::uint64_t> part_done{0};                                   ///< The bytes done; `0` at the start.
  std::atomic<std::uint64_t> part_of{0};                                     ///< The bytes in all; `0` at the start.
  std::atomic<const char *> reason{nullptr};                                 ///< The reason's text; `nullptr` at the start, no reason.
  std::atomic<std::size_t> reason_size{0};                                   ///< Its bytes; `0` at the start.
  std::atomic<bool> retry{false};                                            ///< Whether another try was asked for; `false` at the start.
};

/// The one first start.
Shown s_Shown;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): shared by the admin's core and the emulator's, see the file

}  // namespace

void PublishFirstStart(const admin::KnownSystem *system, const admin::FirstStartState &state) {
  s_Shown.system.store(system, std::memory_order_relaxed);
  s_Shown.reason.store(state.reason.data(), std::memory_order_relaxed);
  s_Shown.reason_size.store(state.reason.size(), std::memory_order_relaxed);
  s_Shown.part_done.store(state.part_done, std::memory_order_relaxed);
  s_Shown.part_of.store(state.part_of, std::memory_order_relaxed);
  s_Shown.phase.store(state.phase, std::memory_order_release);
}

admin::FirstStartState PublishedFirstStart() {
  const admin::FirstStartPhase phase = s_Shown.phase.load(std::memory_order_acquire);
  const char *reason = s_Shown.reason.load(std::memory_order_relaxed);
  return {.phase = phase,
          .part_done = s_Shown.part_done.load(std::memory_order_relaxed),
          .part_of = s_Shown.part_of.load(std::memory_order_relaxed),
          .reason = reason == nullptr ? std::string_view{} : std::string_view{reason, s_Shown.reason_size.load(std::memory_order_relaxed)}};
}

const admin::KnownSystem *PublishedFirstStartSystem() {
  // The phase is read first, so the system that belongs to it is seen.
  static_cast<void>(s_Shown.phase.load(std::memory_order_acquire));
  return s_Shown.system.load(std::memory_order_relaxed);
}

void AskFirstStartRetry() { s_Shown.retry.store(true, std::memory_order_release); }

bool TakeFirstStartRetry() { return s_Shown.retry.exchange(false, std::memory_order_acq_rel); }

}  // namespace prvsly
