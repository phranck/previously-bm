/**
 * @file terminal_link_port.hpp
 * @brief The admin's side of the connection to the NeXT's Telnet, behind an interface the tests can stand in for.
 *
 * `EmulatorTerminalLink` reaches the emulator's connection
 * (`emulator/previous/network/terminal_link.hpp`); `terminal_routes_test.cpp`
 * gives the channel and the route a link of its own.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_TERMINAL_TERMINAL_LINK_PORT_HPP_
#define PRVSLY_INTERFACE_ADMIN_TERMINAL_TERMINAL_LINK_PORT_HPP_

#include "emulator/previous/network/terminal_link.hpp"

#include <cstddef>
#include <span>

namespace prvsly::admin {

/** @brief The connection to the NeXT's Telnet, as the admin uses it; every call from the admin's thread. */
class TerminalLink {
public:
  TerminalLink() = default;
  TerminalLink(const TerminalLink &) = delete;
  TerminalLink &operator=(const TerminalLink &) = delete;
  TerminalLink(TerminalLink &&) = delete;
  TerminalLink &operator=(TerminalLink &&) = delete;
  virtual ~TerminalLink() = default;

  /**
   * @brief Whether a connection could be had now.
   * @return `true` while SLiRP runs, as `terminal::LinkAvailable()`.
   */
  [[nodiscard]] virtual bool Available() const = 0;

  /**
   * @brief Asks for a connection.
   * @return `true` once asked; `false` unless `State()` is `terminal::LinkState::kClosed`, as `terminal::OpenLink()`.
   */
  [[nodiscard]] virtual bool Open() = 0;

  /** @brief Asks for the connection to end, as `terminal::CloseLink()`. */
  virtual void Close() = 0;

  /**
   * @brief Where the connection stands.
   * @return One of `terminal::LinkState`'s values, as `terminal::LinkStateNow()`.
   */
  [[nodiscard]] virtual terminal::LinkState State() const = 0;

  /**
   * @brief Sends bytes to the NeXT.
   * @param bytes The bytes.
   * @return How many were taken from the front of @p bytes, as `terminal::SendToNext()`.
   */
  [[nodiscard]] virtual std::size_t Send(std::span<const char> bytes) = 0;

  /**
   * @brief Takes what the NeXT sent.
   * @param out Where it goes.
   * @return How many bytes were written to @p out, as `terminal::ReceiveFromNext()`.
   */
  [[nodiscard]] virtual std::size_t Receive(std::span<char> out) = 0;
};

/** @brief The emulator's connection to the NeXT's Telnet. */
class EmulatorTerminalLink final : public TerminalLink {
public:
  /** @brief Whether SLiRP runs. @return `terminal::LinkAvailable()`. */
  [[nodiscard]] bool Available() const override { return terminal::LinkAvailable(); }
  /** @brief Asks the emulator's thread for a connection. @return `terminal::OpenLink()`. */
  [[nodiscard]] bool Open() override { return terminal::OpenLink(); }
  /** @brief Asks the emulator's thread to end the connection, through `terminal::CloseLink()`. */
  void Close() override { terminal::CloseLink(); }
  /** @brief Where the emulator's connection stands. @return `terminal::LinkStateNow()`. */
  [[nodiscard]] terminal::LinkState State() const override { return terminal::LinkStateNow(); }
  /** @brief Puts bytes in the ring to the NeXT. @param bytes The bytes. @return `terminal::SendToNext()`. */
  [[nodiscard]] std::size_t Send(std::span<const char> bytes) override { return terminal::SendToNext(bytes); }
  /** @brief Takes bytes from the ring from the NeXT. @param out Where they go. @return `terminal::ReceiveFromNext()`. */
  [[nodiscard]] std::size_t Receive(std::span<char> out) override { return terminal::ReceiveFromNext(out); }
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_TERMINAL_TERMINAL_LINK_PORT_HPP_
