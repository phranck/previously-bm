/**
 * @file pi_admin.hpp
 * @brief The admin on the Pi, whole: its machine, its password on the card, its sessions, its attempts, its routes, its frame, its listening socket and its server.
 *
 * The password hash needs `crypto::ScryptWorkspaceBytes({})` bytes, 16 MiB, of
 * working memory. They are taken from the heap when the admin is made. If the
 * heap has no room, the admin still runs but has no password to check, which
 * means nobody can sign in or set one (`AccessRoutes`).
 *
 * The routes about the NeXT drive the emulator the kernel runs and keep the
 * pictures of its screen on the card (`PiEmulator`, `CardPictures`); their
 * stops, restarts and switchings off run in a task of their own (`JobTask`),
 * so the admin answers meanwhile. The
 * routes of the machine's configuration keep `previous.cfg` and the saved
 * configurations on the card (`CardMachineStore`). The routes of the software
 * catalog keep its file of changes and its covers on the card
 * (`CardSoftwareStore`), and download its CD images into the Discs folder
 * (`CardDiscStore`); a lookup and a download each run in a task of their own
 * over a connection of their own (`JobTask`, `PiTransport`). The routes about the disks
 * stand on the card and the emulator's drives (`CardDiskStore`), and fetch a
 * disk system onto the card (`admin::SystemFetch`), in a task
 * and over a connection of its own as well. On a card's first start the admin
 * fetches the system the card names with it once the network has an address
 * (`admin::FirstStart`), puts how far it is for the screen
 * (`shown_first_start.hpp`), and removes the card's first-system file once the
 * disk is on the card, which the kernel read as it started (`first_start_card.hpp`). The routes
 * that download and upload the files of the list keep them on the card
 * (`CardListedFileStore`). The route that installs a new kernel keeps it on
 * the card where the firmware of this board loads it from (`CardKernelStore`),
 * and so do the routes of the update, which download the newest release's
 * kernel from GitHub in a task and over a connection of their own, check it
 * against the release's signed digests (`ReleaseSignatureCheck`), and restart
 * into it (`admin::UpdateRoutes`); whether the Pi looks for a release on its
 * own is kept on the card (`CardUpdateChoice`).
 * Every build has the discovery documents (`admin::CatalogRoutes`) and the
 * structured UTCP endpoint (`admin::SystemRoutes`), unless the user switches
 * UTCP off. The Terminal's route opens a WebSocket to the NeXT's Telnet
 * (`admin::TerminalRoutes`) while the NeXT's network runs on SLiRP.
 * A test build (`PRVSLY_TEST_API`) additionally has the test loop's
 * keyboard, mouse, screenshot and test-card routes (`PiTestRoutes`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_PI_ADMIN_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_PI_ADMIN_HPP_

#include "boards/raspberry-pi/admin-disks/card_disk_store.hpp"
#include "boards/raspberry-pi/admin-emulator/card_pictures.hpp"
#include "boards/raspberry-pi/admin-emulator/pi_emulator.hpp"
#include "boards/raspberry-pi/admin-machine/card_machine_store.hpp"
#include "boards/raspberry-pi/admin-software/card_disc_store.hpp"
#include "boards/raspberry-pi/admin-software/card_software_store.hpp"
#include "boards/raspberry-pi/admin/card_kernel_store.hpp"
#include "boards/raspberry-pi/admin/card_listed_file_store.hpp"
#include "boards/raspberry-pi/admin/card_password_file.hpp"
#include "boards/raspberry-pi/admin/card_update_choice.hpp"
#include "boards/raspberry-pi/admin/circle_peer.hpp"
#include "boards/raspberry-pi/admin/hash_workspace.hpp"
#include "boards/raspberry-pi/admin/job_task.hpp"
#include "boards/raspberry-pi/admin/pi_board_source.hpp"
#include "boards/raspberry-pi/admin/pi_log_sink.hpp"
#include "boards/raspberry-pi/admin/pi_platform.hpp"
#include "boards/raspberry-pi/admin/starts_file.hpp"
#include "boards/raspberry-pi/circle/headers.hpp"
#include "boards/raspberry-pi/circle/pi_cores.hpp"
#include "boards/raspberry-pi/https/pi_transport.hpp"
#include "boards/raspberry-pi/https/release_signature_check.hpp"
#include "prvsly_test_api.h"
#include "interface/admin-access/attempts.hpp"
#include "interface/admin-access/password.hpp"
#include "interface/admin-access/sessions.hpp"
#include "interface/admin-board/activity_routes.hpp"
#include "interface/admin-board/pi_routes.hpp"
#include "interface/admin-disks/disk_routes.hpp"
#include "interface/admin-emulator/emulator_routes.hpp"
#include "interface/admin-files/file_routes.hpp"
#include "interface/admin-frame/capabilities.hpp"
#include "interface/admin-frame/folder_part.hpp"
#include "interface/admin-frame/frame.hpp"
#include "interface/admin-frame/machine_routes.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-frame/server.hpp"
#include "interface/admin-frame/status_part.hpp"
#include "interface/admin-kernel/kernel_routes.hpp"
#include "interface/admin-listed-files/dimension_rom_routes.hpp"
#include "interface/admin-listed-files/listed_file_routes.hpp"
#include "interface/admin-machine/configuration_routes.hpp"
#include "interface/admin-setup/system_fetch.hpp"
#include "interface/admin-software/software_routes.hpp"
#include "interface/admin-terminal/terminal_link_port.hpp"
#include "interface/admin-terminal/terminal_routes.hpp"
#include "interface/admin-update/update_routes.hpp"

#include "interface/admin-utcp/catalog_routes.hpp"
#include "interface/admin-utcp/system_routes.hpp"

#if PRVSLY_TEST_API
#include "boards/raspberry-pi/admin-test/pi_test_routes.hpp"
#endif

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace prvsly {

/** @brief The admin and everything it stands on, made together. */
class PiAdmin {
public:
  /**
   * @brief An admin that is not listening yet.
   * @param network Circle's network, which is up; it outlives the admin.
   * @param meters What the cores keep of the time they wait, which the admin shows as their load; they outlive the admin.
   * @param sound The Pi's sound, whose output playing the status tells; it outlives the admin.
   * @param starts_read The count of starts the kernel read as it started the admin (`ReadAdminStarts()`), for the spans that prove this run (`admin::StartProof`).
   */
  PiAdmin(CNetSubSystem &network, const PiCoreMeters &meters, Pi4Sound &sound, unsigned starts_read);
  PiAdmin(const PiAdmin &) = delete;
  PiAdmin &operator=(const PiAdmin &) = delete;
  PiAdmin(PiAdmin &&) = delete;
  PiAdmin &operator=(PiAdmin &&) = delete;

  /** @brief Closes every connection. */
  ~PiAdmin() { m_Server.CloseAll(); }

  /**
   * @brief Starts listening.
   * @param port The port.
   * @return `false` if the port cannot be bound or the socket put to listen.
   */
  [[nodiscard]] bool Listen(std::uint16_t port) { return m_Listener.Listen(port); }

  /**
   * @brief Signs the browsers in again that the last restart kept (`TakeKeptSessions()`), before the first step.
   * @param kept The sessions, their ends on the clock `Step()` is given.
   * @param now The time on that clock.
   */
  void RestoreSessions(const admin::KeptSessions &kept, double now);

  /**
   * @brief Accepts the clients that are connected and serves every connection once; it does not wait.
   *
   * The sessions are then published as they stand (`PublishAdminSessions()`)
   * where they changed, so a restart the kernel performs keeps them.
   *
   * @param now The time in seconds on a clock that only goes forward.
   */
  void Step(double now);

  /**
   * @brief Whether the last step left the next piece of an answer waiting for a socket that still takes bytes (`admin::Server::Sending()`).
   * @return `true` if so, and the caller steps again at once; `false` otherwise, which is the default before the first step.
   */
  [[nodiscard]] bool Sending() const { return m_Server.Sending(); }

  /**
   * @brief Whether the last step took bytes from a client (`admin::Server::Receiving()`).
   * @return `true` if so, and the caller steps again at once; `false` otherwise, which is the default before the first step.
   */
  [[nodiscard]] bool Receiving() const { return m_Server.Receiving(); }

  /**
   * @brief How many requests the admin has answered.
   * @return The count since it was made, any answer counted whatever its status; `0` at the start.
   */
  [[nodiscard]] std::uint64_t Handled() const { return m_Frame.Handled(); }

  /**
   * @brief Tells this run's spans the time, so a proven one writes its count (`admin::StartProof::Step()`).
   * @param seconds_up How many seconds the admin has run, from `0` up.
   * @return Which span ended at this step, if any, and whether the card took its count.
   */
  [[nodiscard]] admin::SpanStep ProofStep(double seconds_up) { return m_Proof.Step(seconds_up); }

  /**
   * @brief Whether the admin has a password to check.
   * @return `false` if the heap had no room for the hash's working memory.
   */
  [[nodiscard]] bool HasPassword() const { return !m_Workspace.Bytes().empty(); }

  /**
   * @brief Replaces the admin's password with a new one, as the Control Board's
   *        Set Password... asks (`admin::ChangePassword()`), and signs every
   *        browser out once the new one is kept. Runs in the admin's task,
   *        which owns the password and the sessions.
   * @param typed The new password, UTF-8 of `admin::kPasswordShortest` to
   *        `admin::kPasswordLongest` code points (`admin::Acceptable()`).
   * @return `true` once the card holds the new password's hash and the
   *         sessions are gone; `false` for a password the admin refuses, for
   *         an admin without the hash's working memory (`HasPassword()`), and
   *         where the salt could not be drawn or the card took no hash, and
   *         then the old password and every session stay.
   */
  [[nodiscard]] bool SetPassword(std::string_view typed);

  /**
   * @brief The claim code the Pi shows while the admin has no password (`admin::Frame::ClaimCode()`); it reads the password file.
   * @return The code; `std::nullopt` once the admin has a password.
   */
  [[nodiscard]] std::optional<std::string_view> ClaimCode() { return m_Frame.ClaimCode(); }

private:
  /**
   * @brief Moves the first start on (`admin::FirstStart::Step()`), takes a request to try again, removes the first-system file once the disk is on the card, and puts the state for the screen; nothing for a card that names no system.
   * @param now The time in seconds.
   */
  void StepFirstStart(double now);

  CNetSubSystem *m_pNetwork;                   ///< Circle's network, whose address the first start waits for; never null.
  PiPlatform m_Platform;                       ///< The Pi.
  PiLogSink m_Log;                             ///< Takes the connections' log lines.
  CardPasswordFile m_File;                     ///< Where the password is kept: on the card.
  HashWorkspace m_Workspace;                   ///< The working memory of the hash; empty if there was no room.
  admin::Password m_Password;                  ///< The machine's password; used only if `m_Workspace` is not empty.
  admin::Sessions m_Sessions;                  ///< The browsers signed in.
  admin::KeptSessions m_Published{};           ///< The sessions as `Step()` last published them; none at the start.
  admin::Attempts m_Attempts;                  ///< The wrong answers by source.
  admin::FileRoutes m_Files;                   ///< The files of the interface the kernel was built with.
  PiEmulator m_Emulator;                       ///< The NeXT the kernel runs.
  CardPictures m_Pictures;                     ///< The kept pictures of its screen, on the card.
  CardMachineStore m_MachineStore;             ///< The emulator's configuration and the saved configurations, on the card.
  /// How many parts the tree of files holds before Machines: `1`, the disks'.
  static constexpr std::size_t kFolderPartCount = 1;
  std::array<admin::FolderPart *, kFolderPartCount> m_FolderParts;  ///< What the tree of files holds before Machines: the disks' folders.
  CardSoftwareStore m_SoftwareStore;           ///< The software catalog's file of changes and its covers, on the card.
  CardDiscStore m_DiscStore;                   ///< The Discs folder on the card the catalog's CD images are downloaded into.
  PiTransport m_LookupTransport;               ///< The connection a software lookup fetches over, one of its own, as a transport holds one connection at a time.
  PiTransport m_DownloadTransport;             ///< The connection a download fetches over.
  /// The task the software lookups run in, which the scheduler owns from its constructor on; `nullptr` if the heap had no room for it, and then each runs inside its request.
  JobTask *m_pLookups = nullptr;
  /// The task the downloads of CD images run in, which the scheduler owns from its constructor on; `nullptr` if the heap had no room for it, and then each runs inside its request.
  JobTask *m_pDownloads = nullptr;
  admin::SoftwareRoutes m_Software;            ///< The software catalog, its covers, its lookup and downloads, and the tree's Software folder for the system the disks say the machine boots.
  /// How many parts the tree of files holds after Machines: `1`, the software catalog's.
  static constexpr std::size_t kAfterPartCount = 1;
  std::array<admin::FolderPart *, kAfterPartCount> m_AfterParts;  ///< What the tree of files holds after Machines: the Software folder.
  admin::ConfigurationRoutes m_Configuration;  ///< The machine's configuration: the settled view, the tree of files, the saved ones, and the status's configuration, its file and whether the Pi is set up, which asks the disks whether a system is on the card.
  /// How many parts the status adds to the machine's facts: `3`, the emulator's, the configuration's and the capabilities.
  static constexpr std::size_t kStatusPartCount = 3;
  std::array<const admin::StatusPart *, kStatusPartCount> m_StatusParts;  ///< What the status adds to the machine's facts: the emulator's, the configuration's, then what the routes offer.
  admin::MachineRoutes m_Machine;              ///< The status and the reboot.
  /// The task the stops, restarts and switchings off of the Pi run in, which the scheduler owns from its constructor on; `nullptr` if the heap had no room for it, and then each runs inside its request.
  JobTask *m_pJobs = nullptr;
  admin::EmulatorRoutes m_EmulatorRoutes;      ///< Starting and stopping the NeXT, and the pictures of its screen.
  PiBoardSource m_Board;                       ///< The Pi's temperature, power, supply voltage, memory, card, cores, emulator and sound, for the two sets below.
  admin::PiRoutes m_Pi;                        ///< How the board is doing and what is worth saying about it.
  admin::ActivityRoutes m_Activity;            ///< What Activity Monitor draws, once and as a stream.
  CardDiskStore m_DiskStore;                   ///< The card and the NeXT's drives, as the disk routes use them.
  PiTransport m_SystemTransport;               ///< The connection a disk system's archive is fetched over, one of its own beside the software's two.
  /// The task the fetches of a disk system's archive run in, which the scheduler owns from its constructor on; `nullptr` if the heap had no room for it, and then each fetch runs inside its request.
  JobTask *m_pSystemFetches = nullptr;
  admin::SystemFetch m_SystemFetch;            ///< The fetch of a disk system onto the card, which the disk routes start for `POST /api/setup` and so offer as the job `fetch`.
  admin::DiskRoutes m_Disks;                  ///< The routes about the disks, and the tree's folders about the card.
  admin::FirstStart m_FirstStart;              ///< The fetch of the system the card's first start names, which the disk routes start; at `FirstStartPhase::kNone` for a card that names none.
  CardListedFileStore m_ListedStore;           ///< The files of the list, on the card.
  admin::ListedFileRoutes m_Listed;            ///< The download and the upload of the files of the list.
  admin::JsonBodies m_RomBodies;                      ///< The NeXTdimension ROM's metadata responses.
  admin::DimensionRomRoutes m_DimensionRom;    ///< The NeXTdimension ROM's provenance and installation.
  CardKernelStore m_KernelStore;               ///< This board's kernel on the card, `kBoardKernelName` in the root and in `kKernelPrefixFolder`; the frame asks it before a restart whether the next start finds a kernel.
  admin::KernelBlocks m_KernelBlocks{m_KernelStore};  ///< The one kernel on its way to `m_KernelStore`, which the upload and a release's download share, so one is written at a time.
  admin::KernelRoutes m_Kernel;                ///< The route that installs a new kernel.
  PiTransport m_UpdateTransport;               ///< The connection a release's list and files are fetched over, one of its own.
  /// The task the lookups and installs of a release run in, which the scheduler owns from its constructor on; `nullptr` if the heap had no room for it, and then each runs in the admin's next step.
  JobTask *m_pUpdates = nullptr;
  ReleaseSignatureCheck m_ReleaseSignature;    ///< The check of a release's signature with the release key.
  CardUpdateChoice m_UpdateChoice;             ///< Whether the Pi looks for releases on its own, kept on the card.
  admin::UpdateRoutes m_Update;                ///< The release that runs, the newer ones on GitHub, their notes, the hourly lookup while `m_UpdateChoice` says to look, and the install of the newest into `m_KernelBlocks`.
  admin::CatalogRoutes m_Catalog;              ///< The OpenAPI and UTCP discovery documents, in every build, which list what `m_Frame` serves, so a release lists none of the test loop's operations.
  admin::SystemRoutes m_System;                ///< The structured UTCP state and control endpoint, in every build.
  admin::EmulatorTerminalLink m_TerminalLink;  ///< The emulator's connection to the NeXT's Telnet, which `m_Terminal` opens.
  admin::TerminalRoutes m_Terminal;            ///< The Terminal's route, `GET /api/terminal`, which is there while the NeXT's network runs on SLiRP.
#if PRVSLY_TEST_API
  PiTestRoutes m_Test;                         ///< The test loop's routes: the screen, the keys, the mouse, the test card, the log and the removal of a downloaded CD image from `m_DiscStore`; only a test build has them.
#endif
  /// How many sets of routes the frame is asked after its own: `16` in a test build, `15` in a release, which leaves out only the test loop's.
  static constexpr std::size_t kRouteSetCount = PRVSLY_TEST_API ? 16 : 15;
  std::array<admin::Routes *, kRouteSetCount> m_RouteSets;  ///< The sets of routes the frame asks after its own, in this order: the files, the machine's, the configuration's, the software catalog's, the NeXT's, the board's, the activity's, the disks', the list's, the dimension ROM's, the kernel's, the update's, discovery, UTCP, the Terminal's, the test loop's.
  /// What the sets offer the page, the status's last part and a member of the setup: made after the sets, so its span is of an array that is there, while the status's parts and the disks hold its address from before and read it only at a request.
  admin::Capabilities m_Capabilities;
  CardStartsFile m_StartsFile;                 ///< The start counter on the card, which `m_Proof` writes.
  admin::StartProof m_Proof;                   ///< This run's spans, which write the start counter as they open and are proven.
  admin::Frame m_Frame;                        ///< Decides about the requests.
  CircleListener m_Listener;                   ///< The listening socket.
  admin::Server m_Server;                      ///< Moves the bytes between the sockets and the connections.
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_PI_ADMIN_HPP_
