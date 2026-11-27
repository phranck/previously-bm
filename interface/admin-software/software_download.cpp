/**
 * @file software_download.cpp
 * @brief The download of a catalog entry's CD image: see `software_download.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-software/software_download.hpp"

#include "core/text/hex_text.hpp"
#include "interface/admin-crypto/sha1.hpp"
#include "interface/admin-crypto/sha256.hpp"
#include "interface/admin-fetch/web_address.hpp"
#include "interface/admin-frame/answer.hpp"
#include "interface/admin-fetch/archive_hosts.hpp"
#include "interface/admin-software/software_reasons.hpp"

#include <algorithm>
#include <array>
#include <span>
#include <utility>

namespace prvsly::admin {

namespace {

using fetch::FetchOutcome;

// The members of a told answer and of a download's state, the Python admin's names (`answers.d.ts`).
constexpr std::string_view kKeyName = "name";        ///< The entry's name.
constexpr std::string_view kKeySize = "size";        ///< The entry's size in bytes.
constexpr std::string_view kKeyFree = "free";        ///< The free bytes.
constexpr std::string_view kKeyGot = "got";          ///< The bytes that arrived.
constexpr std::string_view kKeyEntry = "entry";      ///< The entry's identifier.
constexpr std::string_view kKeyDone = "done";        ///< The bytes arrived so far.
constexpr std::string_view kKeyOf = "of";            ///< The bytes the image has.
constexpr std::string_view kKeyRunning = "running";  ///< Whether the download runs.
constexpr std::string_view kKeyOutcome = "outcome";  ///< How it ended.

/** @brief The digest of the entry's algorithm, as the Python admin's `hashlib.new(entry.algorithm)`. */
class EntryDigest {
public:
  /**
   * @brief A digest for an algorithm.
   * @param algorithm `sha1` or `sha256`, `kDigestAlgorithms`' names; any other hashes nothing and matches no digest.
   */
  explicit EntryDigest(std::string_view algorithm)
      : m_bSha1(algorithm == kDigestAlgorithms.front().name), m_bSha256(algorithm == kDigestAlgorithms.back().name) {}

  /**
   * @brief Hashes more bytes.
   * @param bytes The bytes.
   */
  void Update(std::span<const std::uint8_t> bytes) {
    if (m_bSha1) {
      m_Sha1.Update(bytes);
    } else if (m_bSha256) {
      m_Sha256.Update(bytes);
    }
  }

  /**
   * @brief Whether the bytes hashed have a digest.
   * @param digest The digest in lowercase hexadecimal.
   * @return `true` where the algorithm is known and the digest of every byte hashed is @p digest.
   */
  [[nodiscard]] bool Is(std::string_view digest) {
    if (m_bSha1) {
      return Hex(m_Sha1.Finish()) == digest;
    }
    if (m_bSha256) {
      return Hex(m_Sha256.Finish()) == digest;
    }
    return false;
  }

private:
  /**
   * @brief A digest in lowercase hexadecimal.
   * @param bytes The digest's bytes.
   * @return Its digits.
   */
  static std::string Hex(std::span<const std::uint8_t> bytes) {
    std::string digits(bytes.size() * kHexDigitsPerByte, '\0');
    return WriteHex(bytes, digits) ? digits : std::string{};
  }

  bool m_bSha1;              ///< Whether the algorithm is SHA-1; set by the constructor.
  bool m_bSha256;            ///< Whether the algorithm is SHA-256; set by the constructor.
  crypto::Sha1 m_Sha1{};      ///< The SHA-1 hash; empty at the start.
  crypto::Sha256 m_Sha256{};  ///< The SHA-256 hash; empty at the start.
};

/** @brief Where the body of a download goes: the store, the digest and the count of the state. */
class ImageSink final : public fetch::BodySink {
public:
  /**
   * @brief A sink into a store.
   * @param store The store, its file begun.
   * @param digest The entry's digest.
   * @param state The download's state, whose `done` it counts up to `of`.
   */
  ImageSink(DiscStore &store, EntryDigest &digest, DownloadState &state) : m_pStore(&store), m_pDigest(&digest), m_pState(&state) {}

  bool Take(std::span<const std::uint8_t> piece) override {
    if (!m_pStore->Write(piece)) {
      return false;
    }
    m_pDigest->Update(piece);
    m_pState->done = std::min(m_pState->done + piece.size(), m_pState->of);
    return true;
  }

private:
  DiscStore *m_pStore;        ///< The store; never null.
  EntryDigest *m_pDigest;     ///< The digest; never null.
  DownloadState *m_pState;    ///< The state; never null.
};

/** @brief The hosts a download may reach. */
struct DownloadHosts {
  bool allowed = false;                   ///< Whether the address is an https address at all; `false` by default.
  bool archive = false;                   ///< Whether it is on archive.org, which allows `fetch::kArchiveHosts`; `false` by default.
  std::array<fetch::AllowedHost, 1> own{};  ///< Its own host alone, for any other address; empty by default.
  std::string host{};                     ///< The host's name, which `own` views; empty by default.
};

/**
 * @brief The hosts a download from an address may reach, as the Python admin's `_hosts_for()`: archive.org and its nodes for an address there, because archive.org answers a download from one of them, and the address's own host for any other.
 * @param address The entry's address.
 * @return The hosts; `allowed` `false` for an address that is no https address with a host.
 */
DownloadHosts HostsFor(std::string_view address) {
  DownloadHosts hosts{};
  std::optional<fetch::WebAddress> parts = fetch::ReadWebAddress(address);
  if (!parts) {
    return hosts;
  }
  hosts.allowed = true;
  hosts.archive = fetch::IsArchiveHost(parts->host);
  hosts.host = std::move(parts->host);
  return hosts;
}

/**
 * @brief A told answer with the entry's name.
 * @param reason The reason.
 * @param entry The entry.
 * @return The answer.
 */
DownloadTold Told(std::string_view reason, const SoftwareEntry &entry) { return DownloadTold{.reason = reason, .name = entry.name}; }

}  // namespace

std::string DiscImageName(std::string_view identifier) { return std::string{identifier} + std::string{kDiscImageSuffix}; }

void WriteDownloadTold(json::Writer &writer, const DownloadTold &told) {
  writer.Key(kAnswerKeyReason);
  writer.String(told.reason);
  if (told.name) {
    writer.Key(kKeyName);
    writer.String(*told.name);
  }
  if (told.size) {
    writer.Key(kKeySize);
    writer.Integer(*told.size);
  }
  if (told.free) {
    writer.Key(kKeyFree);
    writer.Integer(static_cast<std::int64_t>(*told.free));
  }
  if (told.got) {
    writer.Key(kKeyGot);
    writer.Integer(static_cast<std::int64_t>(*told.got));
  }
}

void WriteDownloadState(json::Writer &writer, const std::optional<DownloadState> &state) {
  if (!state) {
    writer.Null();
    return;
  }
  writer.BeginObject();
  writer.Key(kKeyEntry);
  writer.String(state->entry);
  writer.Key(kKeyDone);
  writer.Integer(static_cast<std::int64_t>(state->done));
  writer.Key(kKeyOf);
  writer.Integer(static_cast<std::int64_t>(state->of));
  writer.Key(kKeyRunning);
  writer.Bool(state->running);
  writer.Key(kKeyOutcome);
  if (state->outcome) {
    writer.BeginObject();
    WriteDownloadTold(writer, *state->outcome);
    writer.EndObject();
  } else {
    writer.Null();
  }
  writer.EndObject();
}

SoftwareDownloads::SoftwareDownloads(DiscStore &store) : m_pStore(&store) { m_pStore->ClearEnding(kPartSuffix); }

bool SoftwareDownloads::Downloaded(const SoftwareEntry &entry) { return m_pStore->Has(DiscImageName(entry.identifier)); }

std::optional<std::uint64_t> SoftwareDownloads::Room() { return m_pStore->Room(); }

DownloadTold SoftwareDownloads::Start(const SoftwareEntry &entry) {
  if (entry.kind != kKindDisc) {
    return Told(kReasonDownloadNotADisc, entry);
  }
  if (!HostsFor(entry.address).allowed) {
    return Told(kReasonDownloadNotAllowed, entry);
  }
  if (Downloaded(entry)) {
    return Told(kReasonDownloadAlreadyThere, entry);
  }
  if (const std::optional<std::uint64_t> room = Room(); room && std::cmp_less(*room, entry.size)) {
    return DownloadTold{.reason = kReasonDownloadNoRoom, .name = entry.name, .size = entry.size, .free = room};
  }
  if (m_State && m_State->running) {
    return Told(kReasonDownloadBusy, m_Entry);
  }
  m_Entry = entry;
  m_State = DownloadState{.entry = entry.identifier, .done = 0, .of = static_cast<std::uint64_t>(entry.size), .running = true, .outcome = std::nullopt};
  return Told(kReasonDownloadStarted, entry);
}

DownloadReport SoftwareDownloads::Run(fetch::Transport &transport) {
  if (!m_State || !m_State->running) {
    return {};
  }
  const std::string kept = DiscImageName(m_Entry.identifier);
  const std::string written = kept + std::string{kPartSuffix};
  DownloadHosts hosts = HostsFor(m_Entry.address);
  hosts.own.front() = fetch::AllowedHost{.name = hosts.host, .below = false};
  const std::span<const fetch::AllowedHost> allowed = hosts.archive ? std::span<const fetch::AllowedHost>{fetch::kArchiveHosts} : std::span<const fetch::AllowedHost>{hosts.own};

  DownloadTold outcome = Told(kReasonDownloadFailed, m_Entry);
  DownloadReport report{.host = hosts.host, .status = 0, .outcome = {}};
  if (m_pStore->Begin(written)) {
    EntryDigest digest(m_Entry.algorithm);
    ImageSink sink(*m_pStore, digest, *m_State);
    const fetch::FetchRequest request{
        .address = m_Entry.address, .hosts = allowed, .accept = {}, .most_bytes = m_State->of, .silence_seconds = kDownloadSilenceSeconds};
    const fetch::FetchResult result = fetch::Fetch(transport, request, sink);
    report.status = result.status;
    if (result.outcome == FetchOutcome::kNotAllowed) {
      outcome = Told(kReasonDownloadNotAllowed, m_Entry);
    } else if (result.outcome == FetchOutcome::kTooLong || (result.outcome == FetchOutcome::kDone && result.bytes != m_State->of)) {
      // A body longer than the entry is read no further than its size, so it counts as one byte more, as the Python admin's read of `size + 1` does.
      const std::uint64_t got = result.outcome == FetchOutcome::kTooLong ? m_State->of + 1 : result.bytes;
      outcome = DownloadTold{.reason = kReasonDownloadWrongSize, .name = m_Entry.name, .size = m_Entry.size, .got = got};
    } else if (result.outcome == FetchOutcome::kDone && !digest.Is(m_Entry.digest)) {
      outcome = Told(kReasonDownloadWrongDigest, m_Entry);
    } else if (result.outcome == FetchOutcome::kDone && m_pStore->Keep(written, kept)) {
      outcome = Told(kReasonDownloadFinished, m_Entry);
    }
    if (outcome.reason != kReasonDownloadFinished) {
      m_pStore->Drop(written);
    }
  }
  report.outcome = outcome.reason;
  m_Ended = std::move(outcome);
  return report;
}

void SoftwareDownloads::Finish() {
  if (m_State && m_State->running && m_Ended) {
    m_State->running = false;
    m_State->outcome = std::move(m_Ended);
    m_Ended.reset();
  }
}

}  // namespace prvsly::admin
