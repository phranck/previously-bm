/**
 * @file first_start.hpp
 * @brief The fetch of the system a card's first start names, from the
 *        network's coming up to the disk on the card, and how far it is.
 *
 * A card Raspberry Pi Imager wrote from a release names a system in
 * `kFirstSystemFile`. The admin then fetches that system as `POST /api/setup`
 * would (`SystemFetcher`), once the network has an address, and the screen
 * shows how far it is. A fetch that fails stays failed until it is asked to
 * try again. Pure, so `first_start_test.cpp` tests it on the host with a fetch
 * of its own.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_DISKS_FIRST_START_HPP_
#define PRVSLY_INTERFACE_ADMIN_DISKS_FIRST_START_HPP_

#include "interface/admin-disks/job_record.hpp"
#include "interface/admin-disks/known_systems.hpp"

#include <cstdint>
#include <string_view>

namespace prvsly::admin {

/** @brief What starts the fetch of a system and keeps its record: the disk routes (`DiskRoutes`). */
class FetchStarter {
public:
  FetchStarter() = default;
  FetchStarter(const FetchStarter &) = delete;
  FetchStarter &operator=(const FetchStarter &) = delete;
  FetchStarter(FetchStarter &&) = delete;
  FetchStarter &operator=(FetchStarter &&) = delete;
  virtual ~FetchStarter() = default;

  /**
   * @brief Starts fetching a system, as `POST /api/setup` does.
   * @param system The system.
   * @param now The time in seconds on the server's clock.
   * @return `true` once the fetch started, or ended at once; `false` while another job runs, or without a fetch.
   */
  [[nodiscard]] virtual bool StartFetch(const KnownSystem &system, double now) = 0;

  /**
   * @brief The record of the fetch under way, or of the last one.
   * @return It; `nullptr` before the first fetch.
   */
  [[nodiscard]] virtual const JobRecord *FetchRecord() const = 0;
};

/** @brief How far the first start is. */
enum class FirstStartPhase : std::uint8_t {
  kNone,        ///< The card names no system; the default.
  kNetwork,     ///< The network has no address yet.
  kFetching,    ///< The archive arrives.
  kUnpacking,   ///< The disk is unpacked onto the card.
  kDone,        ///< The disk is on the card.
  kFailed,      ///< The fetch failed, and waits to be tried again.
};

/** @brief What the screen shows of the first start. */
struct FirstStartState {
  FirstStartPhase phase = FirstStartPhase::kNone;  ///< How far it is; `kNone` by default.
  std::uint64_t part_done = 0;                     ///< How far the fetching or the unpacking is, in bytes; `0` by default.
  std::uint64_t part_of = 0;                       ///< What it comes to in all, in bytes; `0` by default and while it is not known.
  std::string_view reason{};                       ///< Why the fetch failed, as its record names it, such as `setup.cannot-fetch`; empty by default.
};

/** @brief The first start's fetch. */
class FirstStart {
public:
  /**
   * @brief A first start of a system, or none.
   * @param system The system the card names; `nullptr` for a card that names none, which leaves the first start at `kNone`.
   */
  explicit FirstStart(const KnownSystem *system) : m_pSystem(system), m_State{.phase = system != nullptr ? FirstStartPhase::kNetwork : FirstStartPhase::kNone} {}

  /**
   * @brief Moves the first start on by one step of the admin: starts the fetch once a fetch can reach the network, and follows its record.
   * @param network_ready Whether a fetch can reach the network: an address, the clock set and the trusted certificates loaded (`fetch::Transport::Ready()`).
   * @param starter What starts the fetch and keeps its record.
   * @param now The time in seconds on the server's clock.
   */
  void Step(bool network_ready, FetchStarter &starter, double now);

  /** @brief Tries a failed fetch again, once the network has an address; nothing in any other phase. */
  void Retry();

  /**
   * @brief How far it is.
   * @return The state, as the last `Step()` left it.
   */
  [[nodiscard]] const FirstStartState &State() const { return m_State; }

  /**
   * @brief The system it fetches.
   * @return It; `nullptr` for a card that names none.
   */
  [[nodiscard]] const KnownSystem *System() const { return m_pSystem; }

private:
  const KnownSystem *m_pSystem;  ///< The system; set by the constructor.
  FirstStartState m_State;       ///< How far it is; set by the constructor.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_DISKS_FIRST_START_HPP_
