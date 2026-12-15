/**
 * @file fixture_transport.hpp
 * @brief Offline release transport for scripts/build/boot_device_fixture.py.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */
#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_FIXTURE_TRANSPORT_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_FIXTURE_TRANSPORT_HPP_

#include "boards/raspberry-pi/https/release_signature_check.hpp"
#include "core/text/hex_text.hpp"
#include "interface/admin-crypto/sha256.hpp"
#include "interface/admin-disks/disk_store.hpp"
#include "interface/admin-fetch/fetch.hpp"
#include "interface/admin-fetch/web_address.hpp"
#include "interface/admin-update/release_list.hpp"

#include <algorithm>
#include <array>
#include <string>

namespace prvsly {

/** @brief A test-only card reader behind the normal release HTTP parser and signature gate. */
class FixtureTransport final : public fetch::Transport, public admin::ReleaseSignature {
public:
  /** @brief Bind to a generated card.
   * @param card Mounted fixture.
   * @param pin Compiled SHA-256 over the public key and original boot settings. */
  FixtureTransport(admin::DiskStore &card, std::string_view pin) : m_Card(card), m_Pin(pin) {}

  /** @brief Read the fixture identity. @return True only for this key, selector and command line. */
  bool Ready() override {
    crypto::Sha256 hash;
    constexpr std::string_view key = "/pvtest/public.der";
    if (m_Card.FileBytes(key) != m_Key.size() || !m_Card.ReadAt(key, 0, m_Key)) {
      return false;
    }
    hash.Update(Bytes(m_Key));
    for (const auto *path : {"/config.txt", "/cmdline.txt"}) {
      const auto size = m_Card.FileBytes(path);
      if (!size || !*size || *size > 8192) {
        return false;
      }
      std::string data(*size, ' ');
      if (!m_Card.ReadAt(path, 0, data)) {
        return false;
      }
      crypto::Sha256 part;
      part.Update(Bytes(data));
      hash.Update(part.Finish());
    }
    std::string hex(64, '0');
    return WriteHex(hash.Finish(), hex) && hex == m_Pin;
  }

  /** @brief Check a signed manifest. @param sums Exact bytes. @param signature DER signature. @return True for a valid pinned signature. */
  bool Verifies(std::span<const std::uint8_t> sums, std::span<const std::uint8_t> signature) override {
    return Ready() && ReleaseSignatureCheck::VerifyWith(sums, signature, Bytes(m_Key));
  }

  /** @brief Use a synthetic address. @return A fixed public address for the URL policy. */
  std::optional<fetch::Ipv4Address> Resolve(std::string_view /*host*/) override {
    return fetch::Ipv4Address{140, 82, 121, 6};  // Synthetic public address for Fetch's policy. No socket.
  }

  /** @brief Begin a local request. @param host Requested origin. @param port HTTPS port. @return True for a matching card and port. */
  bool Open(const fetch::Ipv4Address & /*address*/, std::string_view host, std::uint16_t port, unsigned /*silence*/) override {
    m_Origin = "https://" + std::string{host};
    m_Request.clear();
    m_Path.clear();
    m_Position = 0;
    return port == fetch::kHttpsPort && Ready();
  }

  /** @brief Buffer a request fragment. @param bytes Request bytes. @return False for overflow. */
  bool Send(std::span<const std::uint8_t> bytes) override {
    if (bytes.size() > 4096 - m_Request.size()) {
      return false;
    }
    m_Request.append(bytes.begin(), bytes.end());
    return true;
  }

  /** @brief Stream a response. @param into Destination. @return Byte count or no value for an error. */
  std::optional<std::size_t> Receive(std::span<std::uint8_t> into) override {
    if (m_Path.empty()) {
      if (!Select()) {
        return std::nullopt;
      }
      const auto size = m_Card.FileBytes(m_Path);
      if (!size || *size > 64U * 1024U * 1024U) {
        return std::nullopt;
      }
      m_Size = *size;
      m_Header = "HTTP/1.1 200 OK\r\nContent-Length: " + std::to_string(m_Size) + "\r\n\r\n";
    }
    if (!m_Header.empty()) {
      const auto count = std::min(into.size(), m_Header.size());
      std::copy_n(m_Header.begin(), count, into.begin());
      m_Header.erase(0, count);
      return count;
    }
    const auto count = std::min(into.size(), m_Size - m_Position);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): DiskStore reads into a character buffer.
    if (count && !m_Card.ReadAt(m_Path, m_Position, {reinterpret_cast<char *>(into.data()), count})) {
      return std::nullopt;
    }
    m_Position += count;
    return count;
  }

  /** @brief Offer the matching tag for this fallback boot only. No file or setting changes. */
  void AfterRollback() { m_Reverted = true; }

  /** @brief Discard the selected file. */
  void Close() override { m_Path.clear(); }

private:
  /** @brief View card data as bytes. @param data Raw file. @return Read-only bytes. */
  static std::span<const std::uint8_t> Bytes(std::span<const char> data) {
    return {reinterpret_cast<const std::uint8_t *>(data.data()), data.size()};  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): byte view.
  }

  /** @brief Map exact URLs to fixed files. @return False for any other request. */
  bool Select() {
    constexpr std::string_view get = "GET ";
    const auto end = m_Request.find(' ', get.size());
    if (!m_Request.starts_with(get) || end == std::string::npos) {
      return false;
    }
    const auto url = m_Origin + m_Request.substr(get.size(), end - get.size());
    if (url == admin::kReleaseListAddress) {
      m_Path = m_Reverted ? "/pvtest/after.json" : "/pvtest/releases.json";
      return true;
    }
    for (const auto *name : {"previously-pi4.img", "previously-pi5.img", "previously-boot.tar", "SHA256SUMS", "SHA256SUMS.sig"}) {
      if (url == std::string{"https://github.com/phranck/previously-bm/releases/download/fixture/"} + name) {
        m_Path = std::string{"/pvtest/"} + name;
        return true;
      }
    }
    return false;
  }

  admin::DiskStore &m_Card;       ///< Test medium.
  bool m_Reverted = false;        ///< The startup check reported a fallback.
  std::string m_Pin;              ///< Compiled pin.
  std::array<char, 91> m_Key{};   ///< P-256 SubjectPublicKeyInfo.
  std::string m_Origin;           ///< Synthetic HTTPS origin.
  std::string m_Request;          ///< Bounded request.
  std::string m_Path;             ///< Fixed fixture path.
  std::string m_Header;           ///< Remaining response header.
  std::size_t m_Size = 0;         ///< Body length.
  std::size_t m_Position = 0;     ///< Body bytes served.
};
}  // namespace prvsly
#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_FIXTURE_TRANSPORT_HPP_
