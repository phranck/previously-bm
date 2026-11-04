/**
 * @file responder.hpp
 * @brief When an mDNS responder sends what: its probes, its announcements,
 *        its answers, and a new name when another host has its own.
 *
 * RFC 6762's schedule for one host's address record. Once the host has an
 * address, three probes go out 250 ms apart (section 8.1), and 250 ms
 * after the last, without a rival, the name is the host's. Two
 * announcements follow, one second apart (section 8.3), and again whenever
 * the address changes (section 8.4). A query for the name is answered:
 * straight back to a querier on another port than `kPort` (section 6.7),
 * else to the group, at most once a second (section 6). Where another host
 * claims the name for itself (`FindRival()`), the responder takes the name
 * with `-2`, `-3` and on, up to `-99`, and probes again (section 9).
 *
 * The caller owns the socket and the clock: it passes each message
 * received, and calls `Tick()` often enough for the schedule's 250 ms. What
 * to send comes back as a `Step`. The Pi's caller is a task of Circle's
 * scheduler (`ResponderTask` in `boards/raspberry-pi/network/responder.cpp`).
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_MDNS_RESPONDER_HPP_
#define PRVSLY_CORE_MDNS_RESPONDER_HPP_

#include "core/mdns/message.hpp"
#include "core/text/text_line.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::mdns {

/// A time on the caller's clock, in milliseconds, which only goes forward.
/// The Pi passes the milliseconds since boot (`Now` in
/// `boards/raspberry-pi/network/responder.cpp`).
using Milliseconds = std::chrono::milliseconds;

/// What a step tells the caller beside the message it sends. The Pi's task
/// logs each one but `kNone` (`ResponderTask::Handle`).
enum class Event {
  /// Nothing; the default. The Pi logs nothing.
  kNone,
  /// Probing found no rival: the name is the host's. The Pi logs
  /// `"Answers to name.local"`, and from now on gives the name out as the
  /// Pi's (`ResponderName` in `responder.cpp`).
  kSettled,
  /// Another host claims the name: `Name()` is the next one, probed for
  /// anew. The Pi logs a warning naming the rival and the next name.
  kTaken,
  /// Every name to `-99` is taken: the responder sends nothing more. The Pi
  /// logs an error and ends its task, and the Pi's name is the hostname
  /// setting again.
  kGaveUp,
  /// The host's address changed: it is announced again. The Pi logs the new
  /// address.
  kMoved,
};

/** @brief What to do after a call. */
struct Step {
  /// The message to send, up to `kWrittenMax` bytes; empty, the default,
  /// for none. It lies in the responder's buffer and is valid until the next
  /// call.
  std::span<const std::uint8_t> send;
  /// `true` to send it back to the query's sender and port; `false`, the
  /// default, to send it to `kGroup` on `kPort`.
  bool to_sender = false;
  /// What happened; `Event::kNone` by default.
  Event event = Event::kNone;
  /// With `Event::kTaken` and `Event::kGaveUp`: the host that claims the
  /// name. All `0` otherwise, and by default.
  Address rival{};
};

/** @brief One host's responder for its address record. */
class Responder {
public:
  /// The probes for a name: `3` (RFC 6762 section 8.1). Each one adds
  /// `kProbeGap` before the name settles.
  static constexpr unsigned kProbes = 3;
  /// Between probes, and from the last to the name being the host's:
  /// 250 ms. The Pi's task runs the schedule at least every 50 ms
  /// (`kTickMicroseconds` in `boards/raspberry-pi/network/responder.cpp`), so
  /// each probe goes out within that of being due.
  static constexpr Milliseconds kProbeGap{250};
  /// The announcements of an address: `2` (section 8.3).
  static constexpr unsigned kAnnouncements = 2;
  /// Between announcements: 1 s.
  static constexpr Milliseconds kAnnouncementGap{1000};
  /// The least time between two messages to the group that answer for the
  /// address: 1 s (section 6). A multicast query that comes sooner after the
  /// last announcement or multicast answer goes unanswered.
  static constexpr Milliseconds kMulticastGap{1000};
  /// The first suffix of a taken name: `2`, so `-2`, as in section 9's
  /// example.
  static constexpr unsigned kFirstSuffix = 2;
  /// The last suffix tried: `99`. A rival's claim of the name with `-99`
  /// makes the responder give up (`Event::kGaveUp`).
  static constexpr unsigned kSuffixMax = 99;

  /**
   * @brief A responder for a host.
   * @param hostname The host's name, without `.local`; at most `kLabelMax`
   *        characters with a suffix. The Pi passes its hostname setting,
   *        `2` to `30` characters (`prvsly_hostname_valid()` in
   *        `core/settings/settings.h`), which leaves room for `-99`. It
   *        outlives the responder.
   */
  explicit Responder(std::string_view hostname);

  /**
   * @brief Runs the schedule.
   *
   * Starts probing once the host has an address, sends each probe and
   * announcement when it is due, and starts announcing again when the
   * address changes. Call it until its step sends nothing and tells
   * nothing, and then at least every `kProbeGap`.
   *
   * @param own The host's address now; all zeros while it has none, which
   *        keeps a waiting responder from probing and leaves a serving one
   *        on the address it has.
   * @param now The time now.
   * @return What to do: a probe or announcement to send to the group, an
   *         event, or nothing.
   */
  Step Tick(const Address &own, Milliseconds now);

  /**
   * @brief Takes a message the host received.
   *
   * A waiting responder, and one that gave up, take nothing.
   *
   * @param message The message, any bytes.
   * @param addresses The host's address and the message's sender's.
   * @param port The sender's port: `kPort` for an mDNS querier, whose answer
   *        goes to the group at most once each `kMulticastGap`; any other
   *        port gets a legacy unicast answer straight back.
   * @param now The time now.
   * @return The answer to send, or the rival whose claim took the name, or
   *         nothing.
   */
  Step Receive(std::span<const std::uint8_t> message, const Addresses &addresses, std::uint16_t port, Milliseconds now);

  /**
   * @brief The name answered to, or probed for.
   * @return The hostname, or after a rival's claim the hostname with a
   *         suffix from `-2` to `-99`. The Pi logs it with each event, and
   *         gives it out as the Pi's name while `Settled()` is `true`.
   */
  [[nodiscard]] const TextLine &Name() const { return m_Name; }

  /**
   * @brief Whether the name is the host's.
   * @return `true` from the step with `Event::kSettled` until a rival
   *         claims it; `false` before, while probing, and after giving up.
   */
  [[nodiscard]] bool Settled() const { return m_Phase == Phase::kServing; }

private:
  /// Where the schedule is.
  enum class Phase {
    kWaiting,  ///< For an address; where a responder starts.
    kProbing,  ///< Probing for `Name()`.
    kServing,  ///< Announcing and answering for `Name()`.
    kGaveUp,   ///< Every name was taken; nothing more is sent.
  };

  /**
   * @brief Probes for the name from now on, the first probe at once.
   * @param now The time now.
   */
  void BeginProbing(Milliseconds now);

  /**
   * @brief Announces an address from now on, the first announcement at once.
   * @param own The address.
   * @param now The time now.
   */
  void BeginAnnouncing(const Address &own, Milliseconds now);

  /**
   * @brief Takes the next name after a rival's claim.
   * @param rival The rival.
   * @param now The time now.
   * @return The step that tells it: `Event::kTaken`, or `Event::kGaveUp`
   *         past `kSuffixMax`.
   */
  Step Yield(const Address &rival, Milliseconds now);

  /**
   * @brief A step that sends what was written into `m_Out`.
   * @param size The bytes written, `0` to `kWrittenMax`; `0` sends nothing.
   * @param to_sender `true` if it goes back to the sender, `false` if to
   *        the group.
   * @return The step.
   */
  Step Sending(std::size_t size, bool to_sender);

  std::string_view m_Hostname;     ///< The name the user chose.
  /// The name answered to: `m_Hostname` at the start, with a suffix after a
  /// rival's claim.
  TextLine m_Name;
  /// Its suffix, from `kFirstSuffix` to one past `kSuffixMax`; `0`, below
  /// `kFirstSuffix` and so none, at the start.
  unsigned m_nSuffix = 0;
  /// Where the schedule is; `Phase::kWaiting` at the start.
  Phase m_Phase = Phase::kWaiting;
  /// The address probed with, or announced; all `0` at the start.
  Address m_Own{};
  /// Probes sent for the name, from `0` to `kProbes`; `0` at the start.
  unsigned m_nProbesSent = 0;
  /// When the next probe, or the end of probing, is due; `0` at the start.
  Milliseconds m_NextProbe{};
  /// Announcements still to send, from `0` to `kAnnouncements`; `0` at the
  /// start.
  unsigned m_nAnnouncementsDue = 0;
  Milliseconds m_NextAnnouncement{}; ///< When the next is due; `0` at the start.
  /// When an announcement or answer last went to the group; none at the
  /// start.
  std::optional<Milliseconds> m_LastMulticast;
  /// The message a step sends; all `0` at the start.
  std::array<std::uint8_t, kWrittenMax> m_Out{};
};

}  // namespace prvsly::mdns

#endif  // PRVSLY_CORE_MDNS_RESPONDER_HPP_
