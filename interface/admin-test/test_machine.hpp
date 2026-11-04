/**
 * @file test_machine.hpp
 * @brief What a test build of the machine lets the test loop do: look at the screen, press keys, move the mouse, show the test card, read the log, and remove the Wi-Fi file.
 *
 * The routes of a test build (`test_routes.hpp`) ask the machine through this
 * and know nothing of the emulator, so `test_routes_test.cpp` tests them on
 * the host with a machine of its own.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_TEST_TEST_MACHINE_HPP_
#define PRVSLY_INTERFACE_ADMIN_TEST_TEST_MACHINE_HPP_

#include "interface/admin-frame/body_leases.hpp"
#include "interface/test-api/test_reply.hpp"

#include <optional>
#include <string_view>

namespace prvsly::admin {

/** @brief The machine as the test loop drives it. */
class TestMachine {
public:
  TestMachine() = default;
  TestMachine(const TestMachine &) = delete;
  TestMachine &operator=(const TestMachine &) = delete;
  TestMachine(TestMachine &&) = delete;
  TestMachine &operator=(TestMachine &&) = delete;
  virtual ~TestMachine() = default;

  /**
   * @brief The NeXT's screen.
   * @return A PPM with a `200` reply, valid until the next screenshot; otherwise the refusal and no picture (`TestApiTakeScreen()`).
   */
  [[nodiscard]] virtual TestApiScreenshot Screen() = 0;

  /**
   * @brief Presses or lets go of a key (`TestApiKey()`).
   * @param query The request's query: `usage`, `pressed` and optionally `id`.
   * @return The reply.
   */
  [[nodiscard]] virtual TestApiReply Key(std::string_view query) = 0;

  /**
   * @brief Moves the mouse and holds its buttons (`TestApiMouse()`).
   * @param query The request's query: `dx`, `dy`, `buttons` and optionally `id`.
   * @return The reply.
   */
  [[nodiscard]] virtual TestApiReply Mouse(std::string_view query) = 0;

  /**
   * @brief Shows the test card in place of the NeXT's picture, or the NeXT's picture again (`TestApiCard()`).
   * @param query The request's query: `show`.
   * @return The reply.
   */
  [[nodiscard]] virtual TestApiReply Card(std::string_view query) = 0;

  /**
   * @brief Removes the card's Wi-Fi file, so a test leaves no credentials behind.
   * @return A `200` reply once the file is gone, also when it was already absent; otherwise the refusal.
   */
  [[nodiscard]] virtual TestApiReply RemoveWifi() = 0;

  /**
   * @brief The log as it is now, in a body of its own that no other answer is given while its connection reads it.
   * @return A body of the log's bytes, whose size is the log's size when this was called, lent until its connection gives it back (`BodyLeases`); `kAbsent` if the log cannot be read; `kBusy` if every body the machine lends is still being sent.
   */
  [[nodiscard]] virtual OpenedBody OpenLog() = 0;

  /**
   * @brief The claim code the machine shows on its screen while the admin has no password, so the test loop claims a test Pi as somebody at its screen would.
   * @return The code; `std::nullopt` while it shows none.
   */
  [[nodiscard]] virtual std::optional<std::string_view> ClaimCode() = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_TEST_TEST_MACHINE_HPP_
