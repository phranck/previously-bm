/**
 * @file responder.cpp
 * @brief The Pi's mDNS responder: see `responder.hpp`.
 *
 * What goes out when is `core/mdns/responder.*`'s; this part brings it the
 * socket, the clock and the Pi's address, and writes what it tells to the
 * log.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/network/responder.hpp"

#include "boards/raspberry-pi/network/log_source.hpp"

#include "boards/raspberry-pi/circle/clock.hpp"
#include "boards/raspberry-pi/circle/headers.hpp"
#include "boards/raspberry-pi/circle/task_creation.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "core/mdns/message.hpp"
#include "core/mdns/responder.hpp"
#include "core/text/text_line.hpp"

#include <circle/net/in.h>
#include <circle/net/ipaddress.h>
#include <circle/net/socket.h>
#include <circle/netdevice.h>
#include <circle/sched/scheduler.h>
#include <circle/sched/task.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <new>
#include <span>

namespace prvsly {

namespace {

/// How often the task looks whether the network runs, before it opens its
/// socket: every `100` ms.
constexpr unsigned kAddressPollMs = 100;
/// How long a receive waits before the schedule runs again: `50000` µs,
/// 50 ms, well below the probes' `mdns::Responder::kProbeGap` of 250 ms, so
/// each probe goes out within 50 ms of its time.
constexpr unsigned kTickMicroseconds = 50000;
/// The separator of an address's bytes in the log: `'.'`.
constexpr char kAddressSeparator = '.';

/**
 * @brief An address as people write it.
 * @param address The address, any.
 * @return It as four numbers from `0` to `255` between dots.
 */
TextLine Dotted(const mdns::Address &address) {
  TextLine text;
  for (std::size_t byte = 0; byte < address.size(); byte++) {
    if (byte != 0) {
      text << kAddressSeparator;
    }
    text << unsigned{address.at(byte)};
  }
  return text;
}

/**
 * @brief The time on Circle's clock, as the schedule counts it.
 * @return The milliseconds since boot, from `0` up.
 */
mdns::Milliseconds Now() { return std::chrono::duration_cast<mdns::Milliseconds>(ClockNow()); }

/**
 * @brief Whether a step leaves nothing to do.
 * @param step The step.
 * @return `true` if it sends nothing and tells nothing, and the task then
 *         waits for a message; `false` if the schedule has more.
 */
bool Quiet(const mdns::Step &step) { return step.send.empty() && step.event == mdns::Event::kNone; }

/** @brief The responder, as a task of Circle's scheduler. */
class ResponderTask : public CTask {
public:
  /**
   * @brief The responder for a network, as the one `ResponderName()` asks.
   * @param network The network; it lives as long as the Pi runs.
   * @param hostname The name to answer to; it lives as long as the Pi runs.
   */
  ResponderTask(CNetSubSystem *network, const char *hostname) : CTask(TASK_STACK_SIZE, FALSE, TaskCreationChecked), m_pNetwork(network), m_Responder(hostname) {
    if (IsValid()) {
      SetName("mdns");
      s_pThis = this;
    }
  }

  ResponderTask(const ResponderTask &) = delete;
  ResponderTask &operator=(const ResponderTask &) = delete;
  ResponderTask(ResponderTask &&) = delete;
  ResponderTask &operator=(ResponderTask &&) = delete;

  /**
   * @brief Forgets the responder, whose name is gone with it; Circle's
   *        scheduler deletes the task once `Run()` returns.
   */
  ~ResponderTask() override { s_pThis = nullptr; }

  /**
   * @brief Waits for the network, then runs the schedule for good: each
   *        step due is sent and logged, then a message is waited for, up to
   *        `kTickMicroseconds`, and answered. Returns without a socket and
   *        once the responder gives up.
   */
  void Run() override {
    while (!m_pNetwork->IsRunning()) {
      CScheduler::Get()->MsSleep(kAddressPollMs);
    }
    CSocket socket(m_pNetwork, IPPROTO_UDP);
    const CIPAddress group(mdns::kGroup.data());
    if (socket.Bind(mdns::kPort) < 0 || socket.SetOptionAddMembership(group) < 0 ||
        socket.SetOptionReceiveTimeout(kTickMicroseconds) < 0) {
      LogLine(kNetworkLogSource, LogError) << "mDNS: no socket on port " << unsigned{mdns::kPort};
      return;
    }
    m_pSocket = &socket;
    for (;;) {
      for (mdns::Step step = m_Responder.Tick(OwnAddress(), Now());; step = m_Responder.Tick(OwnAddress(), Now())) {
        if (!Handle(step, group, mdns::kPort)) {
          return;
        }
        if (Quiet(step)) {
          break;
        }
      }
      CIPAddress from;
      std::uint16_t port = 0;
      const int got = socket.ReceiveFrom(m_Received.data(), static_cast<unsigned>(m_Received.size()), 0, &from, &port);
      if (got <= 0) {
        continue;
      }
      // Set only now, as a message came: CIPAddress::CopyTo() asserts an
      // address that was set (lib/net/ipaddress.cpp).
      mdns::Addresses addresses{.own = OwnAddress()};
      from.CopyTo(addresses.sender.data());
      const std::span<const std::uint8_t> message =
          std::span<const std::uint8_t>(m_Received).first(static_cast<std::size_t>(got));
      if (!Handle(m_Responder.Receive(message, addresses, port, Now()), from, port)) {
        return;
      }
    }
  }

  /**
   * @brief The name answered to.
   * @return It once probing has settled; `nullptr` before, and without a
   *         responder.
   */
  static const char *Settled() {
    return s_pThis != nullptr && s_pThis->m_Responder.Settled() ? s_pThis->m_Responder.Name().CString() : nullptr;
  }

private:
  /**
   * @brief The Pi's address now.
   * @return It; all zeros while it has none, which keeps a waiting
   *         responder from probing and leaves a serving one on the address
   *         it has (`mdns::Responder::Tick()`).
   */
  [[nodiscard]] mdns::Address OwnAddress() const {
    mdns::Address address{};
    m_pNetwork->GetConfig()->GetIPAddress()->CopyTo(address.data());
    return address;
  }

  /**
   * @brief Sends what a step sends, and logs what it tells.
   *
   * A send that fails is logged as `"mDNS: a message didn't go out"`. Each
   * event has its line: `kSettled` `"Answers to "` and the name with
   * `".local"`, `kTaken` the rival's address and the next name tried,
   * `kMoved` the name's new address, and `kGaveUp` an error naming the last
   * rival.
   *
   * @param step The step.
   * @param sender Where a step that goes back to the sender goes; one that
   *        doesn't goes to `mdns::kGroup`, `224.0.0.251`.
   * @param port The sender's port; a step to the group goes to `5353`
   *        (`mdns::kPort`).
   * @return `false` once the responder gave up (`kGaveUp`), and `Run()` then
   *         ends; `true` otherwise.
   */
  bool Handle(const mdns::Step &step, const CIPAddress &sender, std::uint16_t port) {
    if (!step.send.empty()) {
      const CIPAddress group(mdns::kGroup.data());
      if (m_pSocket->SendTo(step.send.data(), static_cast<unsigned>(step.send.size()), MSG_DONTWAIT,
                            step.to_sender ? sender : group, step.to_sender ? port : mdns::kPort) < 0) {
        LogLine(kNetworkLogSource, LogWarning) << "mDNS: a message didn't go out";
      }
    }
    const std::string_view name = m_Responder.Name().View();
    switch (step.event) {
    case mdns::Event::kNone:
      break;
    case mdns::Event::kSettled:
      LogLine(kNetworkLogSource, LogNotice) << "Answers to " << name << ".local";
      break;
    case mdns::Event::kTaken:
      LogLine(kNetworkLogSource, LogWarning) << "The host at " << Dotted(step.rival).View() << " has the name; trying " << name
                                      << ".local";
      break;
    case mdns::Event::kMoved:
      LogLine(kNetworkLogSource, LogNotice) << name << ".local is now " << Dotted(OwnAddress()).View();
      break;
    case mdns::Event::kGaveUp:
      LogLine(kNetworkLogSource, LogError) << "mDNS: every name to " << name << ".local is taken, the last by "
                                    << Dotted(step.rival).View();
      return false;
    }
    return true;
  }

  // The one responder, for ResponderName(); written and read only by
  // Circle's tasks on core 0, or by a snapshot call that core 0 runs.
  /// The responder, while there is one; `nullptr` before and after.
  static ResponderTask *s_pThis;

  CNetSubSystem *m_pNetwork;      ///< The network, from the constructor.
  mdns::Responder m_Responder;    ///< What to send when, for the hostname.
  /// `Run()`'s socket on mDNS's port, while it runs; `nullptr` before.
  CSocket *m_pSocket = nullptr;
  /// The message last received, up to Circle's `FRAME_BUFFER_SIZE`, `1600`
  /// bytes; all `0` at the start.
  std::array<std::uint8_t, FRAME_BUFFER_SIZE> m_Received{};
};

ResponderTask *ResponderTask::s_pThis = nullptr;

}  // namespace

void StartResponder(CNetSubSystem *network, const char *hostname) {
  // Circle's scheduler owns a valid task and deletes it once Run() returns
  // (lib/sched/scheduler.cpp, TaskStateTerminated).
  static_cast<void>(CheckTaskCreation(new (std::nothrow) ResponderTask(network, hostname)));  // NOLINT(cppcoreguidelines-owning-memory): a valid task belongs to the scheduler
}

const char *ResponderName() { return ResponderTask::Settled(); }

}  // namespace prvsly
