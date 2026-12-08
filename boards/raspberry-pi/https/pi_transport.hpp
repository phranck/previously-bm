/**
 * @file pi_transport.hpp
 * @brief The Pi's DNS and TLS for the admin's HTTPS client (`fetch::Transport`).
 *
 * A connection is a TCP socket of Circle's and an mbed TLS session over it.
 * The session requires the server's certificate: it has to chain to one of
 * Mozilla's root certificates (`CaBundle()`), name the host asked for, and be
 * within its dates by the clock NTP set; TLS 1.2 is the oldest version it
 * accepts. Circle's own TLS socket is not used, because it accepts any
 * certificate where none was added to it and waits for a byte without end.
 *
 * Every call blocks its caller and yields to Circle's scheduler while it
 * waits, so it is called from a task on core 0, where the network runs, such
 * as the admin's job task (`boards/raspberry-pi/admin/job_task.hpp`).
 *
 * Source: mbed TLS 2.28, `include/mbedtls/ssl.h` (`mbedtls_ssl_set_bio()`,
 * `mbedtls_ssl_conf_read_timeout()`, `mbedtls_ssl_read()`); Circle,
 * `include/circle/net/socket.h` (`CSocket::Receive()`, `MSG_DONTWAIT`);
 * circle-stdlib, `include/circle-mbedtls/entropymodule.h` and
 * `threadingmodule.h`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_HTTPS_PI_TRANSPORT_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_HTTPS_PI_TRANSPORT_HPP_

#include "boards/raspberry-pi/circle/headers.hpp"
#include "boards/raspberry-pi/circle/prompt_rounds.hpp"
#include "interface/admin-fetch/fetch.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

/// mbed TLS's session configuration, declared only, so a module that holds a transport (`boards/raspberry-pi/admin`) compiles without mbed TLS's headers; `pi_transport.cpp` includes `<mbedtls/ssl.h>`.
struct mbedtls_ssl_config;
/// mbed TLS's session, declared only, as `mbedtls_ssl_config` is.
struct mbedtls_ssl_context;

namespace prvsly {

/// The shortest wait for a byte, in seconds: `30`. `Open()` takes it where
/// it is given `0`, and where it is given less, so a slow server on a slow
/// line is not cut off.
inline constexpr unsigned kHttpsShortestSilenceSeconds = 30;

/** @brief One TLS connection at a time to a host the admin fetches from. */
class PiTransport final : public fetch::Transport {
public:
  /** @brief A transport with no connection open; the trusted roots are read at the first `Ready()`. */
  PiTransport();

  /** @brief Closes the connection, where one is open. */
  ~PiTransport() override;

  PiTransport(const PiTransport &) = delete;
  PiTransport &operator=(const PiTransport &) = delete;
  PiTransport(PiTransport &&) = delete;
  PiTransport &operator=(PiTransport &&) = delete;

  /**
   * @brief Whether a fetch can begin.
   * @return `true` where the network runs, NTP has set the clock, and the trusted roots were read; `false` otherwise, and on the desktop simulator, which has no transport.
   */
  [[nodiscard]] bool Ready() override;

  /**
   * @brief Resolves a host with Circle's DNS client.
   * @param host A host name or a dotted IPv4 address.
   * @return Its address; none without a network, and where it resolves to none.
   */
  [[nodiscard]] std::optional<fetch::Ipv4Address> Resolve(std::string_view host) override;

  /**
   * @brief Connects and runs the TLS handshake (`fetch::Transport::Open()`).
   * @param address Where to connect.
   * @param host The host the certificate has to name, and the server name sent.
   * @param port The port, from `1` to `65535`.
   * @param silence_seconds How long a wait for a byte may last; below `kHttpsShortestSilenceSeconds`, `0` included, it is that.
   * @return `true` once the certificate is verified; `false` for any failure, which the log names.
   */
  [[nodiscard]] bool Open(const fetch::Ipv4Address &address, std::string_view host, std::uint16_t port, unsigned silence_seconds) override;

  /**
   * @brief Sends bytes over the session.
   * @param bytes All of them go, in as many records as they need.
   * @return `true` once they went; `false` where the connection failed.
   */
  [[nodiscard]] bool Send(std::span<const std::uint8_t> bytes) override;

  /**
   * @brief Receives the next bytes of the session.
   * @param into Where they go.
   * @return How many arrived; `0` where the server closed the session; none where it failed or stayed silent.
   */
  [[nodiscard]] std::optional<std::size_t> Receive(std::span<std::uint8_t> into) override;

  /** @brief Ends the session and closes the socket, where one is open. */
  void Close() override;

  /**
   * @brief Hands mbed TLS bytes to send (its `mbedtls_ssl_send_t`).
   * @param context The transport.
   * @param bytes The bytes.
   * @param length How many.
   * @return How many went, or `MBEDTLS_ERR_NET_SEND_FAILED`.
   */
  static int SendCallback(void *context, const unsigned char *bytes, std::size_t length);

  /**
   * @brief Gives mbed TLS received bytes, waiting for them up to a time (its `mbedtls_ssl_recv_timeout_t`).
   * @param context The transport.
   * @param into Where they go.
   * @param length The most it takes.
   * @param timeout_ms How long to wait, in milliseconds; `Open()` always sets at least `kHttpsShortestSilenceSeconds` of them.
   * @return How many arrived; `MBEDTLS_ERR_SSL_TIMEOUT` after the wait; `MBEDTLS_ERR_NET_CONN_RESET` where the connection ended, closed or broken, which Circle's socket does not tell apart.
   */
  static int ReceiveCallback(void *context, unsigned char *into, std::size_t length, std::uint32_t timeout_ms);

private:
  /** @brief Frees the session and the socket, without telling the server. */
  void Drop();

  std::optional<PromptRoundsHold> m_Rounds{};       ///< Core 0's rounds held while a connection is open, so each window the reader opens is announced in the next round rather than at the next interrupt; none while closed, which is the default.
  std::unique_ptr<CSocket> m_pSocket{};             ///< The open TCP connection; none while closed, which is the default.
  std::unique_ptr<mbedtls_ssl_config> m_pConfig{};  ///< The session's configuration; none while closed, which is the default.
  std::unique_ptr<mbedtls_ssl_context> m_pSsl{};    ///< The session; none while closed, which is the default.
  std::array<std::uint8_t, FRAME_BUFFER_SIZE> m_Received{};  ///< The last segment the socket gave, `FRAME_BUFFER_SIZE` (`1600`) bytes at most, as `CSocket::Receive()` drops what does not fit; all `0` at the start.
  std::size_t m_nReceivedRead = 0;                  ///< How much of it mbed TLS took, from `0` to `m_nReceivedLength`; `0` at the start.
  std::size_t m_nReceivedLength = 0;                ///< How long it is; `0` at the start, and while none is kept.
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_HTTPS_PI_TRANSPORT_HPP_
