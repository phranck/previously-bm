/**
 * @file password_request_test.cpp
 * @brief Tests the bounded admin password request queue (`password_request.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-access/password_request.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::ConsumePasswordRequestState;
using prvsly::admin::PasswordRequestState;
using prvsly::admin::PublishPasswordRequestAvailability;
using prvsly::admin::QueuePasswordRequest;
using prvsly::admin::ResetPasswordRequests;
using prvsly::admin::RunPasswordRequest;
using prvsly::admin::kPasswordBytesMax;
using prvsly::test::Check;

/// The name every check of this test reports under.
constexpr const char *kName = "password request";
/// The password every queued request carries.
constexpr std::string_view kGood = "a good password";
/// A second password, which a second producer offers while the first is pending.
constexpr std::string_view kAnother = "another password";

/**
 * @brief Whether a captured view of the queue buffer contains only zero bytes.
 * @param text The view captured by a setter.
 * @return `true` if every byte is zero.
 */
bool Cleared(std::string_view text) { return std::ranges::all_of(text, [](char byte) { return byte == 0; }); }

/** @brief A queue no admin has published refuses requests until one does. */
void TestUnavailable() {
  ResetPasswordRequests();
  Check(ConsumePasswordRequestState() == PasswordRequestState::kUnavailable && !QueuePasswordRequest(kGood), kName,
        "an unavailable admin refuses the request");
  PublishPasswordRequestAvailability(true);
  Check(ConsumePasswordRequestState() == PasswordRequestState::kIdle, kName, "an available admin starts idle");
}

/** @brief What a test's callback sees. */
struct Call {
  std::string_view seen{};  ///< The password view passed by the queue; empty by default.
  bool result = true;     ///< The result to return; `true` by default.
  int calls = 0;          ///< How often the callback ran; `0` by default.
};

/**
 * @brief Records a password and returns the requested result.
 * @param text The password view passed by the queue.
 * @param context The `Call` to update.
 * @return `Call::result`.
 */
bool SetPasswordForTest(std::string_view text, void *context) {
  Call &call = *static_cast<Call *>(context);
  ++call.calls;
  Check(text == kGood, kName, "the consumer receives the complete password");
  call.seen = text;
  return call.result;
}

/** @brief A pending request blocks a second one, and its success is reported once with its buffer cleared. */
void TestChanged() {
  ResetPasswordRequests();
  PublishPasswordRequestAvailability(true);
  Check(QueuePasswordRequest(kGood) && ConsumePasswordRequestState() == PasswordRequestState::kBusy && !QueuePasswordRequest(kAnother),
        kName, "a pending request reports busy and rejects a second producer");
  Call call;
  RunPasswordRequest(SetPasswordForTest, &call);
  Check(call.seen.size() == kGood.size() && Cleared(call.seen), kName, "the consumer overwrites the whole plaintext buffer");
  Check(ConsumePasswordRequestState() == PasswordRequestState::kChanged && ConsumePasswordRequestState() == PasswordRequestState::kIdle &&
            ConsumePasswordRequestState() == PasswordRequestState::kIdle,
        kName, "a successful result is consumed once and then stays idle");
}

/** @brief A failed change clears its buffer too and is reported once. */
void TestFailed() {
  ResetPasswordRequests();
  PublishPasswordRequestAvailability(true);
  static_cast<void>(QueuePasswordRequest(kGood));
  Call call;
  call.result = false;
  RunPasswordRequest(SetPasswordForTest, &call);
  Check(Cleared(call.seen) && ConsumePasswordRequestState() == PasswordRequestState::kFailed &&
            ConsumePasswordRequestState() == PasswordRequestState::kIdle,
        kName, "a failed request clears its buffer and reports failure once");
}

/** @brief An oversized password is refused, and an idle queue or a null setter calls nothing. */
void TestLimitsAndIdleConsumer() {
  ResetPasswordRequests();
  PublishPasswordRequestAvailability(true);
  Check(!QueuePasswordRequest(std::string(kPasswordBytesMax + 1, 'x')) && ConsumePasswordRequestState() == PasswordRequestState::kIdle,
        kName, "an oversized password is refused without changing the queue");
  Call call;
  RunPasswordRequest(SetPasswordForTest, &call);
  Check(call.calls == 0 && ConsumePasswordRequestState() == PasswordRequestState::kIdle, kName, "an idle queue calls no setter");
  RunPasswordRequest(nullptr, nullptr);
  Check(call.calls == 0 && ConsumePasswordRequestState() == PasswordRequestState::kIdle, kName, "a null setter is refused without a call");
}

}  // namespace

int main() {
  TestUnavailable();
  TestChanged();
  TestFailed();
  TestLimitsAndIdleConsumer();
  ResetPasswordRequests();
  return prvsly::test::Finish();
}
