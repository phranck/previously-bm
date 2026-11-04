/**
 * @file responder.cpp
 * @brief When an mDNS responder sends what: see `responder.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/mdns/responder.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::mdns {

namespace {

/// The separator before a suffix: `'-'`, so the name after a rival's claim
/// is the hostname with `-2` and on.
constexpr char kSuffixSeparator = '-';

/**
 * @brief A step that sends nothing and tells something.
 * @param event What it tells: `Event::kSettled`, `kTaken`, `kGaveUp` or
 *        `kMoved`.
 * @param rival With `Event::kTaken` and `Event::kGaveUp`, the rival; all `0`
 *        by default, for the others.
 * @return The step.
 */
Step Telling(Event event, const Address &rival = {}) {
  return {.send = {}, .to_sender = false, .event = event, .rival = rival};
}

}  // namespace

Responder::Responder(std::string_view hostname) : m_Hostname(hostname) { m_Name << hostname; }

Step Responder::Tick(const Address &own, Milliseconds now) {
  if (m_Phase == Phase::kWaiting && own != Address{}) {
    m_Own = own;
    BeginProbing(now);
  }
  if (m_Phase == Phase::kProbing && now >= m_NextProbe) {
    m_NextProbe = now + kProbeGap;
    if (m_nProbesSent < kProbes) {
      m_nProbesSent++;
      return Sending(WriteProbe(m_Out, m_Name.View(), m_Own), false);
    }
    m_Phase = Phase::kServing;
    BeginAnnouncing(m_Own, now);
    return Telling(Event::kSettled);
  }
  if (m_Phase != Phase::kServing) {
    return {};
  }
  if (own != m_Own && own != Address{}) {
    BeginAnnouncing(own, now);
    return Telling(Event::kMoved);
  }
  if (m_nAnnouncementsDue == 0 || now < m_NextAnnouncement) {
    return {};
  }
  m_nAnnouncementsDue--;
  m_NextAnnouncement = now + kAnnouncementGap;
  m_LastMulticast = now;
  return Sending(WriteAnnouncement(m_Out, m_Name.View(), m_Own), false);
}

Step Responder::Receive(std::span<const std::uint8_t> message, const Addresses &addresses, std::uint16_t port,
                        Milliseconds now) {
  if (m_Phase != Phase::kProbing && m_Phase != Phase::kServing) {
    return {};
  }
  if (m_Phase == Phase::kServing) {
    const std::optional<Question> question = FindQuestion(message, m_Name.View());
    if (question) {
      if (port != kPort) {
        return Sending(WriteLegacyAnswer(m_Out, m_Name.View(), m_Own, *question), true);
      }
      if (m_LastMulticast && now - *m_LastMulticast < kMulticastGap) {
        return {};
      }
      m_LastMulticast = now;
      return Sending(WriteAnnouncement(m_Out, m_Name.View(), m_Own), false);
    }
  }
  const std::optional<Address> rival = FindRival(message, m_Name.View(), addresses);
  if (!rival) {
    return {};
  }
  return Yield(*rival, now);
}

void Responder::BeginProbing(Milliseconds now) {
  m_Phase = Phase::kProbing;
  m_nProbesSent = 0;
  m_NextProbe = now;
}

void Responder::BeginAnnouncing(const Address &own, Milliseconds now) {
  m_Own = own;
  m_nAnnouncementsDue = kAnnouncements;
  m_NextAnnouncement = now;
}

Step Responder::Yield(const Address &rival, Milliseconds now) {
  m_nSuffix = m_nSuffix < kFirstSuffix ? kFirstSuffix : m_nSuffix + 1;
  if (m_nSuffix > kSuffixMax) {
    m_Phase = Phase::kGaveUp;
    return Telling(Event::kGaveUp, rival);
  }
  m_Name = TextLine{} << m_Hostname << kSuffixSeparator << m_nSuffix;
  BeginProbing(now);
  return Telling(Event::kTaken, rival);
}

Step Responder::Sending(std::size_t size, bool to_sender) {
  return {.send = std::span<const std::uint8_t>(m_Out).first(size), .to_sender = to_sender, .event = Event::kNone, .rival = {}};
}

}  // namespace prvsly::mdns
