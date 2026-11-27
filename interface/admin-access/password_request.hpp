/**
 * @file password_request.hpp
 * @brief A bounded password handoff from the emulator context to the admin task.
 *
 * The producer copies at most `kPasswordBytesMax` bytes into one shared buffer.
 * Atomics publish the buffer and its result between the two contexts. The admin
 * task calls `RunPasswordRequest()` with its own password objects, and the buffer
 * is overwritten before the result becomes visible.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_ACCESS_PASSWORD_REQUEST_HPP_
#define PRVSLY_INTERFACE_ADMIN_ACCESS_PASSWORD_REQUEST_HPP_

#include "interface/admin-access/password.hpp"

#include <cstdint>
#include <string_view>

namespace prvsly::admin {

/** @brief What the producer learns about its password request. */
enum class PasswordRequestState : std::uint8_t {
  kIdle,        ///< No request is waiting or running.
  kBusy,        ///< A request is being copied, waiting or running.
  kChanged,     ///< The password was changed; consume this result once.
  kFailed,      ///< The admin could not change the password; consume this result once.
  kUnavailable, ///< No running admin accepts a request.
};

/** @brief Clears the queue and marks it unavailable, before concurrent use begins. */
void ResetPasswordRequests();

/**
 * @brief Marks whether a running admin can consume requests.
 * @param available `true` once the admin is listening, `false` otherwise.
 */
void PublishPasswordRequestAvailability(bool available);

/**
 * @brief Copies a password into the one pending slot.
 * @param typed The password bytes, at most `kPasswordBytesMax`.
 * @return `true` once the request is published; `false` if the admin is unavailable,
 *         the input is too long, or another request is pending or running.
 */
[[nodiscard]] bool QueuePasswordRequest(std::string_view typed);

/**
 * @brief Reads the producer-visible state and consumes a terminal result.
 * @return The current state. `kChanged` and `kFailed` return to `kIdle` when read.
 */
[[nodiscard]] PasswordRequestState ConsumePasswordRequestState();

/**
 * @brief Takes the pending buffer for the admin task.
 * @return The password bytes, or a null view when no request is pending.
 */
[[nodiscard]] std::string_view TakePasswordRequest();

/**
 * @brief Overwrites the taken buffer and publishes its result.
 * @param changed Whether the password was changed.
 */
void FinishPasswordRequest(bool changed);

/// The admin's password setter: the password and the context given to `RunPasswordRequest()`.
using PasswordSetter = bool (*)(std::string_view typed, void *context);

/**
 * @brief Runs one pending request with the admin's own setter.
 * @param setter The password setter, called only for a pending request; `nullptr` is ignored.
 * @param context The objects the setter works with, passed through unchanged.
 */
void RunPasswordRequest(PasswordSetter setter, void *context);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_ACCESS_PASSWORD_REQUEST_HPP_
