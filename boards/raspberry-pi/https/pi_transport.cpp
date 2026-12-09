/**
 * @file pi_transport.cpp
 * @brief The Pi's DNS and TLS for the admin's HTTPS client: see `pi_transport.hpp`.
 *
 * The session ends cleanly only with the server's `close_notify`. Circle's
 * socket reports the server's FIN as it reports a reset
 * (`CTCPConnection::Receive()` answers `-NET_ERROR_CONNECTION_RESET` for
 * both once nothing is queued), so a connection that just ends counts as
 * failed: a body without a length that an attacker cut short is then never
 * taken as whole. A body with a length, or chunked, is whole before that
 * (`ResponseReader`), so a server that skips `close_notify` loses nothing.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/https/pi_transport.hpp"

#include "boards/raspberry-pi/circle/clock.hpp"
#include "boards/raspberry-pi/https/ca_bundle.hpp"
#include "boards/raspberry-pi/https/log_source.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "boards/raspberry-pi/network/clock.hpp"
#include "boards/raspberry-pi/network/link.hpp"

#include <circle-mbedtls/entropymodule.h>
#include <circle-mbedtls/threadingmodule.h>
#include <circle/net/in.h>
#include <circle/sched/scheduler.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>

#include <algorithm>
#include <chrono>
#include <string>

namespace prvsly {

namespace {

/// Milliseconds in a second: `1000`, for mbed TLS's read timeout.
constexpr unsigned kMillisecondsPerSecond = 1000;

/// What seeds the random generator besides the hardware's entropy, as mbed TLS asks of each user: the project's name.
constexpr std::string_view kRandomPersonalization = "Previously";

/** @brief The state every connection shares: mbed TLS's threading and entropy on Circle, the random generator, and the trusted roots. */
struct Trust {
  /** @brief Sets mbed TLS up on Circle, seeds the generator and reads the roots; `loaded` says whether all of it worked. */
  Trust() {
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&random);
    mbedtls_x509_crt_init(&roots);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): mbed TLS takes the personalization as bytes.
    const auto *personalization = reinterpret_cast<const unsigned char *>(kRandomPersonalization.data());
    const int seeded = mbedtls_ctr_drbg_seed(&random, mbedtls_entropy_func, &entropy, personalization, kRandomPersonalization.size());
    if (seeded != 0) {
      LogLine(kHttpsLogSource, LogError) << "Cannot seed the random generator: " << seeded;
      return;
    }
    const std::span<const std::uint8_t> bundle = CaBundle();
    const int unread = mbedtls_x509_crt_parse(&roots, bundle.data(), bundle.size());
    if (unread < 0 || roots.version == 0) {
      LogLine(kHttpsLogSource, LogError) << "Cannot read the root certificates: " << unread;
      return;
    }
    if (unread > 0) {
      LogLine(kHttpsLogSource, LogWarning) << unread << " root certificates were not read";
    }
    loaded = true;
  }

  ~Trust() = default;
  Trust(const Trust &) = delete;
  Trust &operator=(const Trust &) = delete;
  Trust(Trust &&) = delete;
  Trust &operator=(Trust &&) = delete;

  CircleMbedTLS::CThreadingModule threading{};  ///< mbed TLS's mutexes as Circle's, set before any other context exists; built first.
  CircleMbedTLS::CEntropyModule hardware{};     ///< The hardware random generator as mbed TLS's entropy source.
  mbedtls_entropy_context entropy{};            ///< The entropy pool, fed by the hardware alone.
  mbedtls_ctr_drbg_context random{};            ///< The random generator every session draws from.
  mbedtls_x509_crt roots{};                     ///< Mozilla's root certificates, as read from `CaBundle()`.
  bool loaded = false;                          ///< Whether the generator is seeded and the roots read; `false` until both are.
};

/**
 * @brief The shared state, built at the first call.
 * @return It; it lives as long as the kernel.
 */
Trust &SharedTrust() {
  static Trust trust;
  return trust;
}

/**
 * @brief The network, once it runs.
 * @return It, or `nullptr` without a network, and before it runs.
 */
CNetSubSystem *RunningNetwork() {
  CNetSubSystem *network = NetworkStack();
  return network != nullptr && network->IsRunning() ? network : nullptr;
}

/**
 * @brief Whether an mbed TLS call only has to be repeated.
 * @param result What it returned.
 * @return `true` for `MBEDTLS_ERR_SSL_WANT_READ` and `MBEDTLS_ERR_SSL_WANT_WRITE`.
 */
bool Again(int result) { return result == MBEDTLS_ERR_SSL_WANT_READ || result == MBEDTLS_ERR_SSL_WANT_WRITE; }

}  // namespace

PiTransport::PiTransport() = default;

PiTransport::~PiTransport() { Close(); }

bool PiTransport::Ready() { return RunningNetwork() != nullptr && ClockSet() && SharedTrust().loaded; }

std::optional<fetch::Ipv4Address> PiTransport::Resolve(std::string_view host) {
  CNetSubSystem *network = RunningNetwork();
  if (network == nullptr) {
    return std::nullopt;
  }
  const std::string name(host);
  CIPAddress address;
  CDNSClient dns(network);
  if (!dns.Resolve(name.c_str(), &address)) {
    LogLine(kHttpsLogSource, LogWarning) << "Cannot resolve " << name;
    return std::nullopt;
  }
  fetch::Ipv4Address resolved{};
  address.CopyTo(resolved.data());
  return resolved;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): the signature is fetch::Transport::Open()'s.
bool PiTransport::Open(const fetch::Ipv4Address &address, std::string_view host, std::uint16_t port, unsigned silence_seconds) {
  Drop();
  CNetSubSystem *network = RunningNetwork();
  Trust &trust = SharedTrust();
  if (network == nullptr || !trust.loaded) {
    return false;
  }
  const std::string name(host);
  m_Rounds.emplace();
  m_pSocket = std::make_unique<CSocket>(network, IPPROTO_TCP);
  if (m_pSocket->Connect(CIPAddress(address.data()), port) < 0) {
    LogLine(kHttpsLogSource, LogWarning) << "Cannot connect to " << name;
    Drop();
    return false;
  }
  m_pConfig = std::make_unique<mbedtls_ssl_config>();
  m_pSsl = std::make_unique<mbedtls_ssl_context>();
  mbedtls_ssl_config_init(m_pConfig.get());
  mbedtls_ssl_init(m_pSsl.get());
  if (mbedtls_ssl_config_defaults(m_pConfig.get(), MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT) != 0) {
    Drop();
    return false;
  }
  mbedtls_ssl_conf_authmode(m_pConfig.get(), MBEDTLS_SSL_VERIFY_REQUIRED);
  mbedtls_ssl_conf_ca_chain(m_pConfig.get(), &trust.roots, nullptr);
  mbedtls_ssl_conf_rng(m_pConfig.get(), mbedtls_ctr_drbg_random, &trust.random);
  mbedtls_ssl_conf_min_version(m_pConfig.get(), MBEDTLS_SSL_MAJOR_VERSION_3, MBEDTLS_SSL_MINOR_VERSION_3);
  mbedtls_ssl_conf_read_timeout(m_pConfig.get(), std::max(silence_seconds, kHttpsShortestSilenceSeconds) * kMillisecondsPerSecond);
  if (mbedtls_ssl_setup(m_pSsl.get(), m_pConfig.get()) != 0 || mbedtls_ssl_set_hostname(m_pSsl.get(), name.c_str()) != 0) {
    Drop();
    return false;
  }
  mbedtls_ssl_set_bio(m_pSsl.get(), this, SendCallback, nullptr, ReceiveCallback);
  int shaken = mbedtls_ssl_handshake(m_pSsl.get());
  while (Again(shaken)) {
    shaken = mbedtls_ssl_handshake(m_pSsl.get());
  }
  if (shaken != 0) {
    LogLine(kHttpsLogSource, LogWarning) << "No TLS session with " << name << ": " << shaken << ", certificate flags "
                                         << mbedtls_ssl_get_verify_result(m_pSsl.get());
    Drop();
    return false;
  }
  return true;
}

bool PiTransport::Send(std::span<const std::uint8_t> bytes) {
  while (!bytes.empty()) {
    if (!m_pSsl) {
      return false;
    }
    const int written = mbedtls_ssl_write(m_pSsl.get(), bytes.data(), bytes.size());
    if (Again(written)) {
      continue;
    }
    if (written <= 0) {
      return false;
    }
    bytes = bytes.subspan(static_cast<std::size_t>(written));
  }
  return true;
}

std::optional<std::size_t> PiTransport::Receive(std::span<std::uint8_t> into) {
  while (m_pSsl) {
    const int read = mbedtls_ssl_read(m_pSsl.get(), into.data(), into.size());
    if (read > 0) {
      return static_cast<std::size_t>(read);
    }
    if (read == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
      return 0;
    }
    if (!Again(read)) {
      // The log names the code in decimal: `MBEDTLS_ERR_SSL_TIMEOUT` (`-26624`) is silence, `MBEDTLS_ERR_NET_CONN_RESET` (`-80`) a connection the server ended or reset.
      LogLine(kHttpsLogSource, LogWarning) << "The TLS session ended without close_notify: " << read;
      return std::nullopt;
    }
  }
  return std::nullopt;
}

void PiTransport::Close() {
  if (m_pSsl) {
    // The server is told the session ends; where it is gone already, that changes nothing here.
    static_cast<void>(mbedtls_ssl_close_notify(m_pSsl.get()));
  }
  Drop();
}

void PiTransport::Drop() {
  if (m_pSsl) {
    mbedtls_ssl_free(m_pSsl.get());
    m_pSsl.reset();
  }
  if (m_pConfig) {
    mbedtls_ssl_config_free(m_pConfig.get());
    m_pConfig.reset();
  }
  m_pSocket.reset();
  m_Rounds.reset();
  m_nReceivedRead = 0;
  m_nReceivedLength = 0;
}

int PiTransport::SendCallback(void *context, const unsigned char *bytes, std::size_t length) {
  auto *transport = static_cast<PiTransport *>(context);
  const int sent = transport->m_pSocket->Send(bytes, static_cast<unsigned>(length), 0);
  return sent < 0 ? MBEDTLS_ERR_NET_SEND_FAILED : sent;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): the signature is mbed TLS's mbedtls_ssl_recv_timeout_t.
int PiTransport::ReceiveCallback(void *context, unsigned char *into, std::size_t length, std::uint32_t timeout_ms) {
  auto *transport = static_cast<PiTransport *>(context);
  const ClockTicks deadline = ClockNow() + std::chrono::duration_cast<ClockTicks>(std::chrono::milliseconds(timeout_ms));
  while (transport->m_nReceivedRead >= transport->m_nReceivedLength) {
    const int got = transport->m_pSocket->Receive(transport->m_Received.data(), static_cast<unsigned>(transport->m_Received.size()), MSG_DONTWAIT);
    if (got < 0) {
      return MBEDTLS_ERR_NET_CONN_RESET;
    }
    if (got > 0) {
      transport->m_nReceivedRead = 0;
      transport->m_nReceivedLength = static_cast<std::size_t>(got);
      break;
    }
    if (ClockNow() >= deadline) {
      return MBEDTLS_ERR_SSL_TIMEOUT;
    }
    CScheduler::Get()->Yield();
  }
  const std::size_t count = std::min(length, transport->m_nReceivedLength - transport->m_nReceivedRead);
  const std::span<const std::uint8_t> waiting = std::span<const std::uint8_t>{transport->m_Received}.subspan(transport->m_nReceivedRead, count);
  std::copy(waiting.begin(), waiting.end(), into);
  transport->m_nReceivedRead += count;
  return static_cast<int>(count);
}

}  // namespace prvsly
