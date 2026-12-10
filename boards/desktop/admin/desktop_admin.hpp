/**
 * @file desktop_admin.hpp
 * @brief The admin on the desktop, whole: its machine, its password, its sessions, its attempts, its routes, its frame and its server.
 *
 * The password, `previous.cfg` and the saved configurations are kept in
 * memory, so a machine starts unclaimed and with neither file, and forgets
 * all three when the program ends. The routes about the NeXT drive a
 * `FixedEmulator` and keep their pictures in memory, because this admin runs
 * beside no emulator, and the Pi's code behind `EmulatorSource` is the only
 * code that drives one. The board's readings come from a `FixedBoard`,
 * because a desktop has no firmware, card or cores of a Pi to read, and the
 * Pi's code behind `BoardSource` is the only code that reads them.
 * The disk routes stand on a card in memory that starts empty
 * (`admin::MemoryDiskStore`), as the desktop has no card. The software
 * catalog's changes and covers are kept in memory as well
 * (`admin::MemorySoftwareStore`), and so are the CD images it downloads
 * (`admin::MemoryDiscStore`). The desktop reaches no network, so a lookup
 * answers `lookup.unreachable` and a download ends `download.failed`, and
 * the update knows of no release.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_DESKTOP_ADMIN_DESKTOP_ADMIN_HPP_
#define PRVSLY_BOARDS_DESKTOP_ADMIN_DESKTOP_ADMIN_HPP_

#include "boards/desktop/admin/admin_server.hpp"
#include "boards/desktop/admin/host_platform.hpp"
#include "interface/admin-access/attempts.hpp"
#include "interface/admin-access/memory_password_file.hpp"
#include "interface/admin-access/password.hpp"
#include "interface/admin-access/sessions.hpp"
#include "interface/admin-board/activity_routes.hpp"
#include "interface/admin-board/fixed_board.hpp"
#include "interface/admin-board/pi_routes.hpp"
#include "interface/admin-crypto/scrypt.hpp"
#include "interface/admin-disks/disk_routes.hpp"
#include "interface/admin-disks/memory_disk_store.hpp"
#include "interface/admin-emulator/emulator_routes.hpp"
#include "interface/admin-emulator/fixed_emulator.hpp"
#include "interface/admin-emulator/memory_pictures.hpp"
#include "interface/admin-frame/capabilities.hpp"
#include "interface/admin-frame/connection.hpp"
#include "interface/admin-frame/folder_part.hpp"
#include "interface/admin-frame/frame.hpp"
#include "interface/admin-frame/machine_routes.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-frame/status_part.hpp"
#include "interface/admin-listed-files/dimension_rom_routes.hpp"
#include "interface/admin-listed-files/listed_file_routes.hpp"
#include "interface/admin-listed-files/memory_listed_file_store.hpp"
#include "interface/admin-machine/configuration_routes.hpp"
#include "interface/admin-machine/memory_machine_store.hpp"
#include "interface/admin-software/memory_disc_store.hpp"
#include "interface/admin-software/memory_software_store.hpp"
#include "interface/admin-software/software_routes.hpp"
#include "interface/admin-update/update_routes.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace prvsly::desktop {

/** @brief The admin and everything it stands on, made together. */
class DesktopAdmin {
public:
  /**
   * @brief An admin that is not listening yet.
   * @param config_path Where the emulator's configuration is, as `GET /api/health` reports it.
   * @param log Takes the log lines; it outlives the admin.
   * @param deadlines The idle and head deadlines of every connection; the admin's, `admin::RequestDeadlines{}`, by default, and shorter ones in `admin_server_test`.
   * @param cost The cost the password hashes at, which its stored line names: the shipped cost, `crypto::ScryptCost{}`, by default, and `crypto::kScryptLeastCost` in `admin_server_test`, which does not test the hash.
   */
  DesktopAdmin(std::string config_path, admin::LogSink &log, admin::RequestDeadlines deadlines = {}, crypto::ScryptCost cost = {});

  /**
   * @brief Starts listening on the loopback.
   * @param port The port; `0` for any port that is free.
   * @return `false` if the server cannot listen.
   */
  [[nodiscard]] bool Listen(std::uint16_t port) { return m_Server.Listen(port); }

  /**
   * @brief The port the admin listens on.
   * @return The port after a successful `Listen()`; `0` before.
   */
  [[nodiscard]] std::uint16_t Port() const { return m_Server.Port(); }

  /**
   * @brief Serves until told to stop.
   * @param stop Set by another thread to end it.
   */
  void Run(const std::atomic<bool> &stop) { m_Server.Run(stop); }

  /**
   * @brief The claim code, which the desktop has no screen to show, so whoever started the admin hands it on (`admin::Frame::ClaimCode()`).
   * @return The code while the admin has no password; `std::nullopt` once it has. Not to be called while `Run()` serves on another thread.
   */
  [[nodiscard]] std::optional<std::string_view> ClaimCode() { return m_Frame.ClaimCode(); }

private:
  HostPlatform m_Platform;                  ///< The machine.
  admin::MemoryPasswordFile m_File;         ///< Where the password is kept: in memory.
  std::vector<std::uint8_t> m_Workspace;    ///< The working memory of the password hash.
  admin::Password m_Password;               ///< The machine's password.
  admin::Sessions m_Sessions;               ///< The browsers signed in.
  admin::Attempts m_Attempts;               ///< The wrong answers by source.
  admin::FixedEmulator m_Emulator;          ///< The NeXT: a stand-in whose guest shuts down at once.
  admin::MemoryPictures m_Pictures;         ///< The kept pictures of its screen, in memory.
  admin::MemoryMachineStore m_MachineStore;  ///< Where `previous.cfg` and the saved configurations are kept: in memory.
  /// How many parts the tree of files holds before Machines: `1`, the disks'.
  static constexpr std::size_t kFolderPartCount = 1;
  std::array<admin::FolderPart *, kFolderPartCount> m_FolderParts;  ///< What the tree of files holds before Machines: the disks' folders.
  admin::MemorySoftwareStore m_SoftwareStore;  ///< The software catalog's file of changes and its covers: in memory, neither there at the start.
  admin::MemoryDiscStore m_DiscStore;       ///< The Discs folder the catalog's CD images land in: in memory, empty at the start, with room that cannot be told.
  admin::SoftwareRoutes m_Software;         ///< The software catalog, its covers, its lookup and downloads, which reach no network here, and the tree's Software folder for the system the disks say the machine boots.
  /// How many parts the tree of files holds after Machines: `1`, the software catalog's.
  static constexpr std::size_t kAfterPartCount = 1;
  std::array<admin::FolderPart *, kAfterPartCount> m_AfterParts;  ///< What the tree of files holds after Machines: the Software folder.
  admin::ConfigurationRoutes m_Configuration;  ///< The routes of the machine's configuration, the tree of files, and what the status says the machine is set to, its file and whether it is set up, which asks the disks whether a system is on the card.
  /// How many parts the status adds to the machine's facts: `3`, the emulator's, the configuration's and the capabilities.
  static constexpr std::size_t kStatusPartCount = 3;
  /// How many sets of routes the frame is asked after its own: `10`, including the software catalog, the listed files, the dimension ROM and the update.
  static constexpr std::size_t kRouteSetCount = 10;
  std::array<const admin::StatusPart *, kStatusPartCount> m_StatusParts;  ///< What the status adds to the machine's facts: the emulator's, the configuration's, then what the routes offer.
  admin::MachineRoutes m_Machine;           ///< The status and the reboot.
  admin::EmulatorRoutes m_EmulatorRoutes;   ///< Starting and stopping the NeXT, and the pictures of its screen.
  admin::FixedBoard m_Board;                ///< The board under the admin: a quiet Pi 5 whose values are set, since the desktop has no hardware to read.
  admin::PiRoutes m_Pi;                     ///< How the board is doing and what is worth saying about it.
  admin::ActivityRoutes m_Activity;         ///< What Activity Monitor draws, once and as a stream.
  admin::MemoryDiskStore m_DiskStore;       ///< The card and the drives the disk routes see: in memory, empty at the start.
  admin::DiskRoutes m_Disks;                ///< The routes about the disks, and the tree's folders about the card.
  admin::MemoryListedFileStore m_ListedStore;  ///< The listed files and the NeXTdimension ROM, in memory.
  admin::ListedFileRoutes m_Listed;         ///< The listed files' download and upload.
  admin::JsonBodies m_RomBodies;                     ///< The NeXTdimension ROM's metadata responses.
  admin::DimensionRomRoutes m_DimensionRom; ///< The NeXTdimension ROM's provenance and installation.
  admin::MemoryUpdateChoice m_UpdateChoice; ///< Whether the simulator looks for releases on its own, kept in memory, so it looks again at the next start.
  admin::UpdateRoutes m_Update;             ///< The update, which reaches no network and has no kernel to write here, so it knows of no release and an install ends `setup.cannot-ask-about-releases`.
  std::array<admin::Routes *, kRouteSetCount> m_RouteSets;  ///< The sets of routes the frame asks after its own, in this order: the machine's, the configuration's, the software catalog's, the NeXT's, the board's, the activity's, the disks', the list's, the dimension ROM's and the update's.
  /// What the sets offer the page, the status's last part and a member of the setup: made after the sets, so its span is of an array that is there, while the status's parts and the disks hold its address from before and read it only at a request.
  admin::Capabilities m_Capabilities;
  admin::Frame m_Frame;                     ///< Decides about the requests.
  AdminServer m_Server;                     ///< Moves the bytes.
};

}  // namespace prvsly::desktop

#endif  // PRVSLY_BOARDS_DESKTOP_ADMIN_DESKTOP_ADMIN_HPP_
