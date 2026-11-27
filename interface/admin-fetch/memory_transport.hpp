/**
 * @file memory_transport.hpp
 * @brief A `Transport` that answers from memory by address, for the host tests of what fetches: the software lookup and the downloads.
 *
 * Each address it knows, `https://host/target` as a request asks for it,
 * answers with the whole response a test gave; any other address goes
 * silent, which `Fetch()` takes for an unreachable host. It records every
 * address asked, so a test can say what was and was not asked. Every name
 * resolves to one public address, so `Fetch()`'s own rules are what decide.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FETCH_MEMORY_TRANSPORT_HPP_
#define PRVSLY_INTERFACE_ADMIN_FETCH_MEMORY_TRANSPORT_HPP_

#include "interface/admin-fetch/fetch.hpp"
#include "interface/admin-fetch/web_address.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace prvsly::fetch {

/// The public address every name resolves to: `140.82.121.6`.
inline constexpr Ipv4Address kMemoryTransportAddress{140, 82, 121, 6};

/**
 * @brief A whole response with status `200` and a body.
 * @param body The body.
 * @return The response, its `Content-Length` the body's bytes.
 */
[[nodiscard]] inline std::string OkResponse(std::string_view body) {
  return "HTTP/1.1 200 OK\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + std::string{body};
}

/**
 * @brief A whole response with a status and no body.
 * @param status The status, such as `404`.
 * @return The response.
 */
[[nodiscard]] inline std::string StatusResponse(int status) { return "HTTP/1.1 " + std::to_string(status) + " Status\r\nContent-Length: 0\r\n\r\n"; }

/** @brief A transport that answers from memory by address. */
class MemoryTransport final : public Transport {
public:
  bool Ready() override { return ready; }

  std::optional<Ipv4Address> Resolve(std::string_view /*host*/) override { return kMemoryTransportAddress; }

  bool Open(const Ipv4Address & /*address*/, std::string_view host, std::uint16_t port, unsigned /*silence_seconds*/) override {
    m_Origin = std::string{kWebScheme} + "://" + std::string{host} + (port == kHttpsPort ? std::string{} : ":" + std::to_string(port));
    m_Request.clear();
    m_Response.reset();
    m_nPosition = 0;
    return true;
  }

  bool Send(std::span<const std::uint8_t> bytes) override {
    m_Request.append(reinterpret_cast<const char *>(bytes.data()), bytes.size());  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the request's bytes as text
    return true;
  }

  std::optional<std::size_t> Receive(std::span<std::uint8_t> into) override {
    if (!m_Response) {
      const std::size_t target_start = m_Request.find(' ') + 1;
      const std::string address = m_Origin + m_Request.substr(target_start, m_Request.find(' ', target_start) - target_start);
      asked.push_back(address);
      const auto found = answers.find(address);
      if (found == answers.end()) {
        return std::nullopt;
      }
      m_Response = found->second;
    }
    if (m_nPosition == m_Response->size()) {
      return 0;
    }
    const std::size_t count = std::min(into.size(), m_Response->size() - m_nPosition);
    std::copy_n(m_Response->begin() + static_cast<std::ptrdiff_t>(m_nPosition), count, into.begin());
    m_nPosition += count;
    return count;
  }

  void Close() override {}

  bool ready = true;                              ///< What `Ready()` says; `true` by default.
  std::map<std::string, std::string> answers{};  ///< The whole response of each address, `https://host/target`; none by default.
  std::vector<std::string> asked{};              ///< The addresses asked, in order; none at the start.

private:
  std::string m_Origin{};                       ///< `https://host` of the open connection, with `:port` where it is not `kHttpsPort`; empty at the start.
  std::string m_Request{};                      ///< What was sent over it; empty at the start.
  std::optional<std::string> m_Response{};      ///< Its response, once the request was read; none at the start.
  std::size_t m_nPosition = 0;                  ///< How much of the response went; `0` at the start.
};

}  // namespace prvsly::fetch

#endif  // PRVSLY_INTERFACE_ADMIN_FETCH_MEMORY_TRANSPORT_HPP_
