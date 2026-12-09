/**
 * @file system_digest.cpp
 * @brief The SHA-1 of a system's fetched disk: see `system_digest.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-test/system_digest.hpp"

#include "interface/admin-disks/card_layout.hpp"

#include <optional>
#include <span>

namespace prvsly::admin {

DigestOutcome DiskDigester::Begin(DiskStore &store, const KnownSystem &system) {
  End(store);
  const std::optional<TextLine> path = NamedDiskPath(system);
  if (!path || !store.FileBytes(path->View())) {
    return DigestOutcome::kAbsent;
  }
  const std::optional<std::uint64_t> bytes = store.OpenSource(path->View());
  m_bOpen = true;
  if (!bytes || !m_Buffer.Allocate(kDigestReadBytes)) {
    End(store);
    return DigestOutcome::kFailed;
  }
  m_pSystem = &system;
  m_Hash = crypto::Sha1{};
  m_nRead = 0;
  m_nBytes = *bytes;
  return DigestOutcome::kReading;
}

void DiskDigester::End(DiskStore &store) {
  if (m_bOpen) {
    static_cast<void>(store.CloseCopy());  // nothing was written, so the close has nothing to report
  }
  m_bOpen = false;
  m_pSystem = nullptr;
  m_Buffer.Reset();
}

SystemDigest DiskDigester::Ask(DiskStore &store, const KnownSystem &system, std::uint64_t from, DigestYield yield) {
  if (from == 0) {
    const DigestOutcome begun = Begin(store, system);
    if (begun != DigestOutcome::kReading) {
      return {.outcome = begun};
    }
  } else if (m_pSystem != &system || from != m_nRead) {
    return {.outcome = DigestOutcome::kElsewhere, .read = m_pSystem == &system ? m_nRead : 0, .of = m_pSystem == &system ? m_nBytes : 0};
  }
  const std::uint64_t until = m_nRead + kDigestBytesPerAsk;
  while (m_nRead < m_nBytes && m_nRead < until) {
    const std::optional<std::size_t> count = store.ReadSource(m_Buffer.Span());
    if (!count || *count == 0) {
      End(store);
      return {};
    }
    const auto *bytes = reinterpret_cast<const std::uint8_t *>(m_Buffer.Span().data());  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the store reads into chars, and the card's bytes are hashed as they lie
    m_Hash.Update(std::span<const std::uint8_t>(bytes, *count));
    m_nRead += *count;
    if (yield != nullptr) {
      yield();
    }
  }
  if (m_nRead < m_nBytes) {
    return {.outcome = DigestOutcome::kReading, .read = m_nRead, .of = m_nBytes};
  }
  const SystemDigest read{.outcome = DigestOutcome::kRead, .digest = m_Hash.Finish(), .read = m_nRead, .of = m_nBytes};
  End(store);
  return read;
}

}  // namespace prvsly::admin
