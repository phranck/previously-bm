/**
 * @file software_download.hpp
 * @brief The download of a catalog entry's CD image into the folder the Discs folder shows, as the Python admin's `downloads.py`.
 *
 * What arrives is a third party's answer. It is read no further than the
 * entry's size, written under a name of its own, `<identifier>.iso.part`, and
 * kept as `<identifier>.iso` only where its size and digest are the entry's.
 * The name is always the entry's identifier, never one the address or the
 * answer chose. An address on archive.org may reach archive.org and its nodes,
 * which archive.org redirects a download to; any other address may reach its
 * own host only. `Fetch()` checks both, and that every host is public.
 *
 * One download runs at a time. `Start()` refuses what cannot be downloaded
 * before anything is asked and marks the download running; `Run()` then does
 * the work, in a task of its own on the Pi, so the admin answers at once.
 * What a download left half written when the admin ended is deleted when the
 * downloads are made.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_DOWNLOAD_HPP_
#define PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_DOWNLOAD_HPP_

#include "interface/admin-fetch/fetch.hpp"
#include "interface/admin-json/json_writer.hpp"
#include "interface/admin-software/disc_store.hpp"
#include "interface/admin-software/software_catalog.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace prvsly::admin {

/// What a downloaded image is called after its entry's identifier: `".iso"`, a suffix the disc slots offer.
inline constexpr std::string_view kDiscImageSuffix = ".iso";

/// What an image is called while it arrives, after `kDiscImageSuffix`: `".part"`, which no slot offers, so half an image is never put in the machine.
inline constexpr std::string_view kPartSuffix = ".part";

/// How long the host may stay silent before a download gives up: `60` seconds, the Python admin's `TIMEOUT_SECONDS`.
inline constexpr unsigned kDownloadSilenceSeconds = 60;

/// Where a downloaded image appears in the File Viewer's tree, before its name: `"/Discs/"`.
inline constexpr std::string_view kDiscsTreePrefix = "/Discs/";

/**
 * @brief What a download answers, or how one ended, as the Python admin's `told()` for a `download.*` reason.
 *
 * Every reason but `download.no-such-entry` carries `name`; `download.no-room`
 * carries `size` and `free`, and `download.wrong-size` `size` and `got`.
 */
struct DownloadTold {
  std::string_view reason{};           ///< The reason of `software_reasons.hpp`; empty by default.
  std::optional<std::string> name{};   ///< The entry's name; none for `download.no-such-entry`, and by default.
  std::optional<std::int64_t> size{};  ///< The entry's size in bytes, for `download.no-room` and `download.wrong-size`; none by default.
  std::optional<std::uint64_t> free{};  ///< The free bytes, for `download.no-room`; none by default.
  std::optional<std::uint64_t> got{};  ///< The bytes that arrived, for `download.wrong-size`; none by default.
};

/** @brief What the download running or last run is doing, as the Python admin's `Downloads.state()`. */
struct DownloadState {
  std::string entry{};                   ///< The entry's identifier; empty by default.
  std::uint64_t done = 0;                ///< The bytes arrived, at most `of`; `0` by default.
  std::uint64_t of = 0;                  ///< The entry's size in bytes; `0` by default.
  bool running = false;                  ///< Whether it runs; `false` by default.
  std::optional<DownloadTold> outcome{};  ///< How it ended: `download.finished`, `download.not-allowed`, `download.wrong-size`, `download.wrong-digest` or `download.failed`; none while it runs, and by default.
};

/** @brief What the board logs of one download. */
struct DownloadReport {
  std::string host{};          ///< The host of the entry's address; empty where no download ran or the address has none, and by default.
  int status = 0;              ///< The last status the host answered; `0` where none arrived, and by default.
  std::string_view outcome{};  ///< The reason the download ended with; empty where none ran, and by default.
};

/**
 * @brief The file name an entry's image is kept under.
 * @param identifier The entry's identifier.
 * @return @p identifier and `kDiscImageSuffix`.
 */
[[nodiscard]] std::string DiscImageName(std::string_view identifier);

/**
 * @brief Writes the members of a told answer into an open object: `reason`, then each value it carries.
 * @param writer The object, open; it is left open.
 * @param told The answer.
 */
void WriteDownloadTold(json::Writer &writer, const DownloadTold &told);

/**
 * @brief Writes a download's state as `GET /api/software` gives it.
 * @param writer A writer at a value's place.
 * @param state The state; none writes `null`.
 */
void WriteDownloadState(json::Writer &writer, const std::optional<DownloadState> &state);

/** @brief The one download that may run, and what came of the last one, as the Python admin's `Downloads`. */
class SoftwareDownloads {
public:
  /**
   * @brief The downloads over a store, which deletes what an earlier run of the admin left half written there.
   * @param store Where the images land; it outlives the downloads.
   */
  explicit SoftwareDownloads(DiscStore &store);

  /**
   * @brief Whether an entry's image is in the store.
   * @param entry The entry.
   * @return `true` where `DiscImageName()` of it is there.
   */
  [[nodiscard]] bool Downloaded(const SoftwareEntry &entry);

  /**
   * @brief The free bytes where the images land.
   * @return The bytes; none where they cannot be told.
   */
  [[nodiscard]] std::optional<std::uint64_t> Room();

  /**
   * @brief What the download running or last run is doing.
   * @return The state; none where nothing was downloaded since the admin started.
   */
  [[nodiscard]] const std::optional<DownloadState> &State() const { return m_State; }

  /**
   * @brief Starts downloading an entry's image, as the Python admin's `Downloads.start()`; `Run()` does the work.
   * @param entry The entry, out of the catalog.
   * @return `download.started`, and the download marked running; or `download.not-a-disc`, `download.not-allowed` for an address that is no https address, `download.already-there`, `download.no-room`, or `download.busy` with the name of the download that runs.
   */
  [[nodiscard]] DownloadTold Start(const SoftwareEntry &entry);

  /**
   * @brief Downloads the image `Start()` started, and keeps it where it is whole; nothing where no download runs.
   *
   * The download stays marked running, without an outcome, until `Finish()`,
   * so the task that runs it can log the report first: a new download asked
   * for while that log line is written is refused as `download.busy` rather
   * than finding the task still busy and running in the admin's own task.
   * @param transport The board's DNS and TLS.
   * @return What the board logs of it: the host, the last status and the outcome, never a body.
   */
  DownloadReport Run(fetch::Transport &transport);

  /** @brief Ends the download `Run()` ran: marks it no longer running and gives it its outcome; nothing where none ran. */
  void Finish();

private:
  DiscStore *m_pStore;                    ///< Where the images land; never null.
  std::optional<DownloadState> m_State{};  ///< The download running or last run; none at the start.
  SoftwareEntry m_Entry{};                 ///< The entry of the download running or last run; the default entry at the start.
  std::optional<DownloadTold> m_Ended{};   ///< How the download `Run()` ran ended, until `Finish()` publishes it; none by default.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_DOWNLOAD_HPP_
