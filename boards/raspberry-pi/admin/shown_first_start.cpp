/**
 * @file shown_first_start.cpp
 * @brief The first start as the Pi shows it: see `shown_first_start.hpp`,
 *        and `host/first_start.h`'s calls, which the front end makes.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/shown_first_start.hpp"

#include "host/first_start.h"

#include "core/network/wifi_scan.hpp"
#include "core/text/copy_text.hpp"
#include "core/text/text_line.hpp"
#include "interface/admin-disks/card_layout.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace prvsly {

namespace {

/** @brief The first start's state, a word each, and the texts the kernel put once. */
struct Shown {
  std::atomic<const admin::KnownSystem *> system{nullptr};                   ///< The system; `nullptr` at the start.
  std::atomic<admin::FirstStartPhase> phase{admin::FirstStartPhase::kNone};  ///< How far it is; `kNone` at the start.
  std::atomic<std::uint64_t> part_done{0};                                   ///< The bytes done; `0` at the start.
  std::atomic<std::uint64_t> part_of{0};                                     ///< The bytes in all; `0` at the start.
  std::atomic<const char *> reason{nullptr};                                 ///< The reason's text; `nullptr` at the start, no reason.
  std::atomic<std::size_t> reason_size{0};                                   ///< Its bytes; `0` at the start.
  std::atomic<bool> retry{false};                                            ///< Whether another try was asked for; `false` at the start.
  std::atomic<bool> wifi{false};                                             ///< Whether the first start uses Wi-Fi; `false`, Ethernet, at the start.
  std::atomic<bool> cable{false};                                            ///< Whether an Ethernet cable is plugged in; `false` at the start.
  std::array<char, kSsidBytesMax + 1> wifi_name{};                           ///< The Wi-Fi network's name and a NUL; empty at the start.
  TextLine disk;                                                             ///< The system's disk on the card; empty at the start.
};

/// The one first start.
Shown s_Shown;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): shared by the kernel, the admin's core and the emulator's, see the file

/**
 * @brief The phase as `host/first_start.h` names it.
 * @param phase The admin's phase.
 * @return The same phase.
 */
prvsly_first_start_phase HostPhaseOf(admin::FirstStartPhase phase) {
  switch (phase) {
    case admin::FirstStartPhase::kNetwork:
      return PRVSLY_FIRST_START_NETWORK;
    case admin::FirstStartPhase::kFetching:
      return PRVSLY_FIRST_START_FETCHING;
    case admin::FirstStartPhase::kUnpacking:
      return PRVSLY_FIRST_START_UNPACKING;
    case admin::FirstStartPhase::kDone:
      return PRVSLY_FIRST_START_DONE;
    case admin::FirstStartPhase::kFailed:
      return PRVSLY_FIRST_START_FAILED;
    case admin::FirstStartPhase::kNone:
      break;
  }
  return PRVSLY_FIRST_START_NONE;
}

}  // namespace

void PublishFirstStartSetting(const admin::KnownSystem &system, bool wifi, std::string_view wifi_name) {
  if (const std::optional<TextLine> disk = admin::NamedDiskPath(system)) {
    s_Shown.disk = *disk;
  }
  CopyText(wifi ? wifi_name : std::string_view{}, std::span{s_Shown.wifi_name});
  s_Shown.wifi.store(wifi, std::memory_order_relaxed);
}

void PublishFirstStart(const admin::KnownSystem *system, const admin::FirstStartState &state) {
  s_Shown.system.store(system, std::memory_order_relaxed);
  s_Shown.reason.store(state.reason.data(), std::memory_order_relaxed);  // NOLINT(bugprone-suspicious-stringview-data-usage): kept with its size, `reason_size`
  s_Shown.reason_size.store(state.reason.size(), std::memory_order_relaxed);
  s_Shown.part_done.store(state.part_done, std::memory_order_relaxed);
  s_Shown.part_of.store(state.part_of, std::memory_order_relaxed);
  s_Shown.phase.store(state.phase, std::memory_order_release);
}

void PublishFirstStartCable(bool plugged) { s_Shown.cable.store(plugged, std::memory_order_relaxed); }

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

extern "C" int prvsly_first_start_read(struct prvsly_first_start *out) {
  const prvsly::admin::FirstStartState state = prvsly::PublishedFirstStart();
  const prvsly::admin::KnownSystem *system = prvsly::s_Shown.system.load(std::memory_order_relaxed);
  if (out == nullptr || system == nullptr || state.phase == prvsly::admin::FirstStartPhase::kNone) {
    return 0;
  }
  *out = {.phase = prvsly::HostPhaseOf(state.phase),
          .system = system->name.data(),  // NOLINT(bugprone-suspicious-stringview-data-usage): a literal of the table of systems, which ends in a NUL
          .disk = prvsly::s_Shown.disk.CString(),
          .done = state.part_done,
          .of = state.part_of,
          .reason = state.reason.data(),  // NOLINT(bugprone-suspicious-stringview-data-usage): handed on with its size, `reason_bytes`
          .reason_bytes = static_cast<unsigned>(state.reason.size()),
          .wifi = prvsly::s_Shown.wifi.load(std::memory_order_relaxed) ? 1 : 0,
          .wifi_name = prvsly::s_Shown.wifi_name.data(),
          .cable = prvsly::s_Shown.cable.load(std::memory_order_relaxed) ? 1 : 0};
  return 1;
}

extern "C" void prvsly_first_start_retry(void) { prvsly::AskFirstStartRetry(); }
