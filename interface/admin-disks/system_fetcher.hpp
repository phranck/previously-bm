/**
 * @file system_fetcher.hpp
 * @brief What the disk routes ask of the job that fetches a system's archive and unpacks its disk onto the card.
 *
 * The job itself lives in `interface/admin-setup/system_fetch.hpp`, beside
 * the 7z reader and the LZMA decoder it needs, which depend on this module;
 * the routes know it only through this interface. A board without it, such
 * as one whose routes are given none, takes no `fetch` job.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_DISKS_SYSTEM_FETCHER_HPP_
#define PRVSLY_INTERFACE_ADMIN_DISKS_SYSTEM_FETCHER_HPP_

#include "core/next/next_folder.hpp"
#include "interface/admin-disks/job_record.hpp"
#include "interface/admin-disks/known_systems.hpp"

#include <cstdint>
#include <string_view>

namespace prvsly::admin {

/// The job of a system fetched and unpacked onto the card, as the Python admin names it: `fetch`.
inline constexpr std::string_view kJobFetch = "fetch";

/// What a fetch's record says it does while the archive arrives (`JobRecord::doing`): `fetching`, which the page says as `installer.doing.fetching`.
inline constexpr std::string_view kFetchDoingFetching = "fetching";

/// What it says while the disk is unpacked: `unpacking`, which the page says as `installer.doing.unpacking`.
inline constexpr std::string_view kFetchDoingUnpacking = "unpacking";

/** @brief The one fetch of a system at a time and its record. */
class SystemFetcher {
public:
  SystemFetcher() = default;
  SystemFetcher(const SystemFetcher &) = delete;
  SystemFetcher &operator=(const SystemFetcher &) = delete;
  SystemFetcher(SystemFetcher &&) = delete;
  SystemFetcher &operator=(SystemFetcher &&) = delete;
  virtual ~SystemFetcher() = default;

  /**
   * @brief Whether a fetch is under way.
   * @return `true` from `Start()` until the fetch has ended, whichever way.
   */
  [[nodiscard]] virtual bool Running() const = 0;

  /**
   * @brief The record of the fetch under way, or of the last one.
   * @return It; `nullptr` until the first `Start()`.
   */
  [[nodiscard]] virtual const JobRecord *Record() const = 0;

  /**
   * @brief Starts fetching a system, or records why it cannot start; call it only while none is running.
   * @param system The system; `nullptr` if the request named none.
   * @param started_at When the record says it starts, from `JobStarts::Next()`.
   * @param now The time in seconds on the server's clock.
   * @param scratch Where the card's folders are listed; its rows are lost.
   */
  virtual void Start(const KnownSystem *system, std::int64_t started_at, double now, next::CardFolder &scratch) = 0;

  /**
   * @brief Moves a running fetch on by one step of the server (`Routes::Tick()`); nothing while none runs.
   * @param now The time in seconds on the server's clock.
   */
  virtual void Tick(double now) = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_DISKS_SYSTEM_FETCHER_HPP_
