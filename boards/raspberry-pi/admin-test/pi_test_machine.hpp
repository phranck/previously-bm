/**
 * @file pi_test_machine.hpp
 * @brief The Pi as the test loop drives it: the emulator's screen, keys, mouse and test card (`interface/test-api/testapi.hpp`), the log, Wi-Fi, admin password and firmware settings files on the card, the files of a card's first start, the downloaded CD images, a fetched system's disk, the first start's system, the profiler's recording (`boards/raspberry-pi/profiler/sampler.hpp`), a hold of the card by the emulator's core, a hold of the log file's writer, and a hold of the admin's own task.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_TEST_PI_TEST_MACHINE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_TEST_PI_TEST_MACHINE_HPP_

#include "boards/raspberry-pi/circle/task_sleep.hpp"
#include "boards/raspberry-pi/storage/card_file_body.hpp"
#include "core/next/next_folder.hpp"
#include "core/profiler/recording_bytes.hpp"
#include "interface/admin-access/claim_code.hpp"
#include "interface/admin-frame/body_leases.hpp"
#include "interface/admin-disks/disk_store.hpp"
#include "interface/admin-software/disc_store.hpp"
#include "interface/admin-test/test_machine.hpp"
#include "interface/test-api/test_reply.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly {

/** @brief The Pi, as a test build's routes drive it. */
class PiTestMachine final : public admin::TestMachine {
public:
  /// Where the machine reads the claim code the Pi shows: a call that copies its digits into the span it is given and returns how many it copied, `0` while the Pi shows none.
  using ClaimCodeSource = std::size_t (*)(std::span<char> out);

  /// What has the next reset of the start counter leave the count as it is: a call that arms that and returns the count the card holds now.
  using StartsKeeper = unsigned (*)();

  /// How the admin's task sleeps through a hold: a call that sleeps for the milliseconds it is given.
  using TaskSleep = void (*)(unsigned milliseconds);

  /**
   * @brief The Pi, as the test routes drive it.
   * @param claim_code Where the claim code the Pi shows is read, never null; the admin passes `PublishedClaimCode()` (`boards/raspberry-pi/admin/shown_claim_code.hpp`), which this module cannot name since the admin's module holds this one.
   * @param keep_starts What keeps the start counter through the next reset, never null; the admin passes `KeepAdminStartsAtNextReset()` (`boards/raspberry-pi/admin/starts_file.hpp`), for the same reason.
   * @param discs The folder the software catalog downloads its CD images into, the admin's own (`CardDiscStore`); it outlives the machine.
   * @param disks The card and drives of the disk routes, the admin's own, where a fetch writes a system's disk; it outlives the machine.
   * @param password_path The admin's password file on the card, which `RemovePassword()` removes; the admin passes `kCardPasswordPath` (`boards/raspberry-pi/admin/card_password_file.hpp`), which this module cannot name since the admin's module holds this one. It outlives the machine.
   */
  PiTestMachine(ClaimCodeSource claim_code, StartsKeeper keep_starts, admin::DiscStore &discs, admin::DiskStore &disks, std::string_view password_path)
      : m_ClaimCode(claim_code), m_KeepStarts(keep_starts), m_pDiscs(&discs), m_pDisks(&disks), m_PasswordPath(password_path) {}

  /**
   * @brief The NeXT's screen.
   * @return What `TestApiTakeScreen()` gives: the PPM, or why there is none. It waits for the emulator's next frame as a Circle task (`SleepAsATask()`), up to the time `interface/test-api/testapi.hpp` names.
   */
  [[nodiscard]] TestApiScreenshot Screen() override;

  /**
   * @brief The cube's own display beside a NeXTdimension's picture.
   * @return What `TestApiTakeScreen()` gives for `TheCubeCapture()`, waiting as `Screen()` does.
   */
  [[nodiscard]] TestApiScreenshot CubeScreen() override;

  /**
   * @brief Presses or lets go of a key.
   * @param query The request's query.
   * @return What `TestApiKey()` gives.
   */
  [[nodiscard]] TestApiReply Key(std::string_view query) override;

  /**
   * @brief Moves the mouse and holds its buttons.
   * @param query The request's query.
   * @return What `TestApiMouse()` gives.
   */
  [[nodiscard]] TestApiReply Mouse(std::string_view query) override;

  /**
   * @brief Shows the test card or the NeXT's picture.
   * @param query The request's query.
   * @return What `TestApiCard()` gives.
   */
  [[nodiscard]] TestApiReply Card(std::string_view query) override;

  /**
   * @brief Removes `PRVSLY_WIFI_CONFIG_PATH` from the card.
   * @return A `200` reply once the file is gone, also when it was already absent; `503 test.wifi-not-removed` for another card result.
   */
  [[nodiscard]] TestApiReply RemoveWifi() override;

  /**
   * @brief Removes the admin's password file from the card, through `card::RemoveReplaced()`, which holds the turn at the shared files.
   * @return A `200` reply once none of the file's names is left, also when none was there; `503 test.password-not-removed` if the card refused a removal.
   */
  [[nodiscard]] TestApiReply RemovePassword() override;

  /**
   * @brief Deletes a CD image from the Discs folder, through the store the constructor was given.
   * @param name The image's file name, as the route checked it.
   * @return What `admin::DiscStore::Remove()` gives.
   */
  [[nodiscard]] admin::DiscRemoval RemoveDisc(std::string_view name) override;

  /**
   * @brief Deletes the disk a fetch of a system wrote, through the disk store the constructor was given.
   * @param system The system, as the route looked it up.
   * @return What `admin::RemoveSystemDisk()` gives.
   */
  [[nodiscard]] admin::DiskFileRemoval RemoveSystem(const admin::KnownSystem &system) override;

  /**
   * @brief Reads the disk a fetch of a system wrote back a part further and hashes it, through the disk store the constructor was given, letting Circle's other tasks run after each read.
   * @param system The system, as the route looked it up.
   * @param from Where the reading goes on from, as the route read it.
   * @return What `admin::DiskDigester::Ask()` gives.
   */
  [[nodiscard]] admin::SystemDigest DigestSystem(const admin::KnownSystem &system, std::uint64_t from) override;

  /**
   * @brief Deletes a copy from the folder of copies, through the disk store the constructor was given.
   * @param name The copy's file name, as the route checked it.
   * @return What `admin::RemoveBackupCopy()` gives.
   */
  [[nodiscard]] admin::DiskFileRemoval RemoveBackup(std::string_view name) override;


  /**
   * @brief Writes a test disk under a system's own name, through the disk store the constructor was given, listing the system's unpacked folder in `m_Scratch`.
   * @param system The system, as the route looked it up.
   * @return What `admin::MakeTestDisk()` gives.
   */
  [[nodiscard]] admin::TestDiskMaking MakeDisk(const admin::KnownSystem &system) override;

  /**
   * @brief The log file as it is now, in a body of its own that no other answer is given while its connection reads it.
   * @return A body over `kLogFilePath` of the size the file has now, lent until its connection gives it back; `kAbsent` if the card cannot open it; `kBusy` if `admin::kBodiesPerConnection` bodies are lent.
   */
  [[nodiscard]] admin::OpenedBody OpenLog() override;

  /**
   * @brief The card's firmware settings as they are now, in a body of its own that no other answer is given while its connection reads it.
   * @return A body over `admin::kConfigPath` of the size the file has now, lent until its connection gives it back; `kAbsent` if the card cannot open it; `kBusy` if `admin::kBodiesPerConnection` bodies are lent, the log's included.
   */
  [[nodiscard]] admin::OpenedBody OpenFirmwareConfig() override;

  /**
   * @brief Replaces `admin::kConfigPath` on the card whole, through `card::WriteReplaced()`, which holds the turn at the shared files.
   * @param text The new file, as the route checked it.
   * @return A `200` reply once @p text is the file; `503 test.firmware-config-not-written` if the card refused a step, and then the old file stays.
   */
  [[nodiscard]] TestApiReply ReplaceFirmwareConfig(std::string_view text) override;

  /**
   * @brief A file of a card's first start as it is now, in a body of its own that no other answer is given while its connection reads it.
   * @param file The file, as the route looked it up.
   * @return A body over `FirstStartFilePath()` of the size the file has now, lent until its connection gives it back; `kAbsent` if the card holds none or cannot open it; `kBusy` if `admin::kBodiesPerConnection` bodies are lent, the log's and the firmware settings' included.
   */
  [[nodiscard]] admin::OpenedBody OpenFirstStartFile(FirstStartFile file) override;

  /**
   * @brief Replaces a file of a card's first start on the card whole, through `card::WriteReplaced()`, which holds the turn at the shared files.
   * @param file The file, as the route looked it up.
   * @param text The new file, as the route checked it.
   * @return A `200` reply once @p text is the file at `FirstStartFilePath()`; `503 test.first-start-file-not-written` if the card refused a step, and then the old file stays.
   */
  [[nodiscard]] TestApiReply ReplaceFirstStartFile(FirstStartFile file, std::string_view text) override;

  /**
   * @brief Removes a file of a card's first start from the card, through `card::RemoveReplaced()`, which holds the turn at the shared files.
   * @param file The file, as the route looked it up.
   * @return A `200` reply once none of the names of `FirstStartFilePath()` is left, also when none was there; `503 test.first-start-file-not-removed` if the card refused a removal.
   */
  [[nodiscard]] TestApiReply RemoveFirstStartFile(FirstStartFile file) override;

  /**
   * @brief The claim code the Pi shows on its screen.
   * @return The digits the source the constructor was given copies, in the machine's own copy, which the next call replaces; `std::nullopt` where it copies none.
   */
  [[nodiscard]] std::optional<std::string_view> ClaimCode() override;

  /**
   * @brief Starts the profiler's recording on every core (`profiler::Start()`), and logs the start with its period.
   * @param period_us The time between two samples of a core, in microseconds.
   * @return What `profiler::Start()` did, in the routes' words.
   */
  [[nodiscard]] admin::ProfileStart StartProfile(std::uint32_t period_us) override;

  /**
   * @brief Stops the profiler's recording (`profiler::Stop()`), and logs the stop with the seconds the recording holds.
   * @return What `profiler::Stop()` did, in the routes' words. With `kStopped`: the period, the seconds from the oldest record any core holds to the stop, the bytes `OpenProfile()` hands over, and for each of the Pi's `kPiCores` cores the bytes it wrote, four for each word, and the records it gave up.
   */
  [[nodiscard]] admin::ProfileStopped StopProfile() override;

  /**
   * @brief Hands the stopped recording over, read from the cores' rings where they lie.
   * @param recording Where it goes: a header of `PRVSLY_COMMIT`, the board's name, the clock, the period, the cores' figures and the marks' names of `host/profiler.hpp`, and then each core's ring.
   * @return `kOpened` once @p recording holds it; `kRecording` while a recording runs; `kNone` before the first start.
   */
  [[nodiscard]] admin::ProfileOpen OpenProfile(profiler::RecordingBytes &recording) override;

  /**
   * @brief Asks the emulator's core to hold the card's lock (`card::RequestHold()`), which it takes at the NeXT's next tick in `prvsly_mouse_read()`.
   * @param ms How long, as the route checked it.
   * @return What `card::RequestHold()` gives: `false` while an earlier hold is not taken yet.
   */
  [[nodiscard]] bool HoldCard(std::uint32_t ms) override;

  /**
   * @brief Asks the core that writes the log file to wait before its next piece (`log_hold::Request()`), and logs a line, which the writer takes the hold at.
   * @param ms How long, as the route checked it.
   * @return What `log_hold::Request()` gives: `false` while an earlier hold is not taken yet, and then nothing is logged.
   */
  [[nodiscard]] bool HoldLog(std::uint32_t ms) override;

  /**
   * @brief Logs the hold, then sleeps the admin's task as a Circle task through `m_SleepTask`, so the network's task goes on taking connections meanwhile.
   * @param ms How long, as the route checked it.
   */
  void HoldAdmin(std::uint32_t ms) override;

  /**
   * @brief Has the next reset of the start counter leave the count as it is, through the keeper the constructor was given, and logs the count.
   * @return The count the card holds now, which the next boot reads and raises by one.
   */
  [[nodiscard]] unsigned KeepStartsAtNextRestart() override;

private:
  /// The bodies the machine lends, one per connection the admin keeps: each holds a path of `card::kPathBytes`, `640` bytes, and a FatFs file with its sector buffer of `FF_MAX_SS`, `512` bytes.
  using Bodies = admin::BodyLeases<CardFileBody, admin::kBodiesPerConnection>;

  /**
   * @brief A file on the card, in a body of its own.
   * @param path The file's path from the card's root.
   * @return A body over it of the size it has now, lent until its connection gives it back; `kAbsent` if the card cannot open it; `kBusy` if every body is lent.
   */
  [[nodiscard]] admin::OpenedBody OpenCardFile(std::string_view path);

  Bodies m_Bodies;  ///< The bodies of the log, of the firmware settings and of the files of a card's first start lent to answers; none lent at the start.
  ClaimCodeSource m_ClaimCode;  ///< Where the claim code is read, from the constructor; never null.
  StartsKeeper m_KeepStarts;    ///< What keeps the start counter through the next reset, from the constructor; never null.
  admin::DiscStore *m_pDiscs;   ///< The Discs folder, from the constructor; never null.
  admin::DiskStore *m_pDisks;   ///< The card and drives of the disk routes, from the constructor; never null.
  std::string_view m_PasswordPath;  ///< The admin's password file on the card, from the constructor.
  next::CardFolder m_Scratch;   ///< Where `MakeDisk()` lists a system's unpacked folder; empty at the start, and its rows mean nothing between calls.
  admin::DiskDigester m_Digester;  ///< The reading of a system's disk that `DigestSystem()` goes on with; none at the start.
  /// How `HoldAdmin()` sleeps: `SleepAsATask()`, called through this pointer as the screen capture calls it, so the scheduler gate (`scripts/gates/scheduler_callers.txt`) finds that reviewed function at the top of the chain in a test build as in a release.
  TaskSleep m_SleepTask = SleepAsATask;
  std::array<char, admin::kClaimCodeDigits> m_ShownCode{};  ///< The claim code `ClaimCode()` read last, which its answer views; all `0` bytes at the start.
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_TEST_PI_TEST_MACHINE_HPP_
