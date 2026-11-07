/**
 * @file password_request.cpp
 * @brief The bounded admin password handoff: see `password_request.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-access/password_request.hpp"

#include "core/text/secure_text.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>

namespace prvsly::admin {

namespace {

/** @brief The queue's state across the producer and the admin task. */
enum class Phase : std::uint8_t {
  kIdle,      ///< No request is held.
  kPreparing, ///< The producer owns the buffer and is copying it.
  kPending,   ///< The buffer is published for the admin task.
  kWorking,   ///< The admin task owns the buffer and is changing the password.
  kChanged,   ///< The password changed and the producer has not consumed the result.
  kFailed,    ///< The change failed and the producer has not consumed the result.
};

/// The shared plaintext buffer, written by the producer and overwritten by the consumer.
std::array<char, kPasswordBytesMax> s_Text{};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one handoff buffer
/// The bytes in use, written before `kPending` and cleared before the result.
std::size_t s_Length = 0;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): owned by the queue's states
/// The queue's current phase.
std::atomic<Phase> s_Phase{Phase::kIdle};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the handoff itself
/// Whether an admin task consumes requests.
std::atomic<bool> s_Available{false};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): published by the admin task

}  // namespace

void ResetPasswordRequests() {
  s_Available.store(false, std::memory_order_release);
  ClearTextSecurely(s_Text);
  s_Length = 0;
  s_Phase.store(Phase::kIdle, std::memory_order_release);
}

void PublishPasswordRequestAvailability(bool available) { s_Available.store(available, std::memory_order_release); }

bool QueuePasswordRequest(std::string_view typed) {
  if (typed.size() > kPasswordBytesMax || !s_Available.load(std::memory_order_acquire)) {
    return false;
  }
  Phase expected = Phase::kIdle;
  if (!s_Phase.compare_exchange_strong(expected, Phase::kPreparing, std::memory_order_acq_rel, std::memory_order_acquire)) {
    return false;
  }
  std::ranges::copy(typed, s_Text.begin());
  s_Length = typed.size();
  s_Phase.store(Phase::kPending, std::memory_order_release);
  return true;
}

PasswordRequestState ConsumePasswordRequestState() {
  if (!s_Available.load(std::memory_order_acquire)) {
    return PasswordRequestState::kUnavailable;
  }
  for (;;) {
    const Phase phase = s_Phase.load(std::memory_order_acquire);
    if (phase == Phase::kIdle) {
      return PasswordRequestState::kIdle;
    }
    if (phase == Phase::kPreparing || phase == Phase::kPending || phase == Phase::kWorking) {
      return PasswordRequestState::kBusy;
    }
    Phase expected = phase;
    if (s_Phase.compare_exchange_strong(expected, Phase::kIdle, std::memory_order_acq_rel, std::memory_order_acquire)) {
      return phase == Phase::kChanged ? PasswordRequestState::kChanged : PasswordRequestState::kFailed;
    }
  }
}

std::string_view TakePasswordRequest() {
  Phase expected = Phase::kPending;
  if (!s_Phase.compare_exchange_strong(expected, Phase::kWorking, std::memory_order_acq_rel, std::memory_order_acquire)) {
    return {nullptr, 0};
  }
  return {s_Text.data(), s_Length};
}

void RunPasswordRequest(PasswordSetter setter, void *context) {
  if (setter == nullptr) {
    return;
  }
  const std::string_view typed = TakePasswordRequest();
  if (typed.data() == nullptr) {
    return;
  }
  FinishPasswordRequest(setter(typed, context));
}

void FinishPasswordRequest(bool changed) {
  ClearTextSecurely(s_Text);
  s_Length = 0;
  s_Phase.store(changed ? Phase::kChanged : Phase::kFailed, std::memory_order_release);
}

}  // namespace prvsly::admin
