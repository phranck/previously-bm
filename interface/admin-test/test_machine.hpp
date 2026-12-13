/**
 * @file test_machine.hpp
 * @brief What a test build of the machine lets the test loop do: look at the screen, press keys, move the mouse, show the test card, read the log, remove the Wi-Fi file, the admin password, a downloaded CD image, a fetched system's disk and a copy of a disk, hash a fetched system's disk, write a test disk under a system's name, name the system a card's first start fetches, read and replace the firmware settings, read, replace and remove the files of a card's first start, record a profile, have the emulator's core hold the card, have the log file's writer wait, and keep the admin's start counter through a restart.
 *
 * The routes of a test build (`test_routes.hpp`) ask the machine through this
 * and know nothing of the emulator, so `test_routes_test.cpp` tests them on
 * the host with a machine of its own.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_TEST_TEST_MACHINE_HPP_
#define PRVSLY_INTERFACE_ADMIN_TEST_TEST_MACHINE_HPP_

#include "core/profiler/recording_bytes.hpp"
#include "core/settings/first_start_files.hpp"
#include "interface/admin-frame/body_leases.hpp"
#include "interface/admin-software/disc_store.hpp"
#include "interface/admin-test/system_digest.hpp"
#include "interface/admin-test/system_removal.hpp"
#include "interface/admin-test/test_disk.hpp"
#include "interface/test-api/test_reply.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace prvsly::admin {

/// The shortest hold of the card `TestMachine::HoldCard()` is asked for: `1` ms.
inline constexpr std::uint32_t kCardHoldMsMin = 1;
/// The longest hold of the card `TestMachine::HoldCard()` is asked for: `2000` ms, below the three seconds after which the Pi's watch of the emulator's core reports it as stalled (`Core1Watch::kStall` in `core/watch/core1_watch.hpp`).
inline constexpr std::uint32_t kCardHoldMsMax = 2000;
/// The shortest hold of the log file's writer `TestMachine::HoldLog()` is asked for: `1` ms.
inline constexpr std::uint32_t kLogHoldMsMin = 1;
/// The longest hold of the log file's writer `TestMachine::HoldLog()` is asked for: `2000` ms, as long as the card's.
inline constexpr std::uint32_t kLogHoldMsMax = 2000;
/// The shortest hold of the admin `TestMachine::HoldAdmin()` is asked for: `1` ms.
inline constexpr std::uint32_t kAdminHoldMsMin = 1;
/// The longest hold of the admin `TestMachine::HoldAdmin()` is asked for: `600000` ms, ten minutes, more than the three minutes a request held the admin on next4 in #786.
inline constexpr std::uint32_t kAdminHoldMsMax = 600000;

/** @brief What came of starting a profile. */
enum class ProfileStart : std::uint8_t {
  kStarted,     ///< Every core records, and a recording stopped before is gone.
  kRecording,   ///< A recording runs already and goes on as it was.
  kBadPeriod,   ///< The machine does not sample at that period, and nothing changed.
  kNoMemory,    ///< The machine has no memory for the recording, and nothing changed.
  kCoreSilent,  ///< A core did not answer the start. The recording counts as running.
};

/** @brief What came of stopping a profile. */
enum class ProfileStop : std::uint8_t {
  kStopped,       ///< No core records any more, and the recording can be read.
  kNotRecording,  ///< No recording ran; the default.
  kCoreSilent,    ///< A core did not answer the stop. The recording counts as running.
};

/** @brief What came of opening the stopped recording. */
enum class ProfileOpen : std::uint8_t {
  kOpened,     ///< The recording is taken, to be read until the next start.
  kRecording,  ///< A recording runs, so there is none to read yet.
  kNone,       ///< No recording was started since the machine started.
};

/** @brief What a stopped recording says of one core. */
struct ProfileCore {
  std::uint64_t bytes_written = 0;        ///< The bytes of every record the core wrote, those it gave up included; `0` by default.
  std::uint64_t records_overwritten = 0;  ///< The records that gave way to newer ones; `0` by default.
};

/** @brief What a stop answers. */
struct ProfileStopped {
  ProfileStop outcome = ProfileStop::kNotRecording;       ///< What came of the stop; the figures after it hold only with `kStopped`. `kNotRecording` by default.
  std::uint32_t period_us = 0;                            ///< The time between two samples of a core, in microseconds; `0` by default.
  double seconds_held = 0.0;                              ///< The seconds from the oldest record any core holds to the stop; `0` by default.
  std::uint64_t bytes = 0;                                ///< The bytes of the recording as a download hands it over; `0` by default.
  std::array<ProfileCore, profiler::kCoresMax> cores{};   ///< Each core's figures, core 0's first; all `0` by default.
  std::size_t core_count = 0;                             ///< How many of `cores` the machine has; `0` by default.
};

/** @brief The machine as the test loop drives it. */
class TestMachine {
public:
  TestMachine() = default;
  TestMachine(const TestMachine &) = delete;
  TestMachine &operator=(const TestMachine &) = delete;
  TestMachine(TestMachine &&) = delete;
  TestMachine &operator=(TestMachine &&) = delete;
  virtual ~TestMachine() = default;

  /**
   * @brief The NeXT's screen.
   * @return A PPM with a `200` reply, valid until the next screenshot; otherwise the refusal and no picture (`TestApiTakeScreen()`).
   */
  [[nodiscard]] virtual TestApiScreenshot Screen() = 0;

  /**
   * @brief The cube's own display, slot `0`, beside a NeXTdimension's picture.
   * @return A PPM with a `200` reply, valid until the next screenshot of it; otherwise the refusal and no picture, `503` with `"no picture yet"` while the emulator copies the cube's display nowhere (`TestApiTakeScreen()` with `TheCubeCapture()`).
   */
  [[nodiscard]] virtual TestApiScreenshot CubeScreen() = 0;

  /**
   * @brief Presses or lets go of a key (`TestApiKey()`).
   * @param query The request's query: `usage`, `pressed` and optionally `id`.
   * @return The reply.
   */
  [[nodiscard]] virtual TestApiReply Key(std::string_view query) = 0;

  /**
   * @brief Moves the mouse and holds its buttons (`TestApiMouse()`).
   * @param query The request's query: `dx`, `dy`, `buttons` and optionally `id`.
   * @return The reply.
   */
  [[nodiscard]] virtual TestApiReply Mouse(std::string_view query) = 0;

  /**
   * @brief Shows the test card in place of the NeXT's picture, or the NeXT's picture again (`TestApiCard()`).
   * @param query The request's query: `show`.
   * @return The reply.
   */
  [[nodiscard]] virtual TestApiReply Card(std::string_view query) = 0;

  /**
   * @brief Removes the card's Wi-Fi file, so a test leaves no credentials behind.
   * @return A `200` reply once the file is gone, also when it was already absent; otherwise the refusal.
   */
  [[nodiscard]] virtual TestApiReply RemoveWifi() = 0;

  /**
   * @brief Removes the admin's password file, so the machine has no password from that moment, shows the claim code its last start drew, and a check can claim it as a new owner would.
   * @return A `200` reply once the file is gone under every name a replacement leaves, also when it was already absent; otherwise the refusal. Sessions open before the call stay open until a password is set again.
   */
  [[nodiscard]] virtual TestApiReply RemovePassword() = 0;

  /**
   * @brief Deletes a CD image from the folder the software catalog downloads into (`DiscStore::Remove()`), so a check leaves no image behind.
   * @param name The image's file name, which the route has checked: not empty, with no path separator and no `..`.
   * @return What came of it.
   */
  [[nodiscard]] virtual DiscRemoval RemoveDisc(std::string_view name) = 0;

  /**
   * @brief Deletes the disk a fetch of a system wrote (`RemoveSystemDisk()`), so a check that fetched a system leaves the card as it found it.
   * @param system The system, which the route has looked up.
   * @return What came of it.
   */
  [[nodiscard]] virtual DiskFileRemoval RemoveSystem(const KnownSystem &system) = 0;

  /**
   * @brief Reads the disk a fetch of a system wrote back from the card a part further and hashes it (`DiskDigester::Ask()`), so a check compares it with the disk its archive was made from.
   * @param system The system, which the route has looked up.
   * @param from Where the reading goes on from: `0` to start anew, or where the ask before left it.
   * @return Where the reading stands, with the disk's SHA-1 once it is read whole, or why there is none. The caller has no copy and no fetch running, because the disk is read as the source of the store's copy.
   */
  [[nodiscard]] virtual SystemDigest DigestSystem(const KnownSystem &system, std::uint64_t from) = 0;

  /**
   * @brief Deletes a copy from the folder of copies (`RemoveBackupCopy()`), so a check that backed a disk up leaves the card as it found it.
   * @param name The copy's file name, which the route has checked: not empty, with no path separator and no `..`.
   * @return What came of it.
   */
  [[nodiscard]] virtual DiskFileRemoval RemoveBackup(std::string_view name) = 0;


  /**
   * @brief Writes a test disk of zeros under a system's own name (`MakeTestDisk()`), so a check can copy, insert and restore a disk that is none of the owner's, and `RemoveSystem()` removes it again.
   * @param system The system, which the route has looked up.
   * @return What came of it. The caller has no copy of the disk routes running, because the disk is written as the target of the store's copy.
   */
  [[nodiscard]] virtual TestDiskMaking MakeDisk(const KnownSystem &system) = 0;

  /**
   * @brief The log as it is now, in a body of its own that no other answer is given while its connection reads it.
   * @return A body of the log's bytes, whose size is the log's size when this was called, lent until its connection gives it back (`BodyLeases`); `kAbsent` if the log cannot be read; `kBusy` if every body the machine lends is still being sent.
   */
  [[nodiscard]] virtual OpenedBody OpenLog() = 0;


  /**
   * @brief The card's firmware settings, `config.txt`, as they are now, in a body of its own that no other answer is given while its connection reads it.
   * @return A body of the file's bytes, whose size is the file's size when this was called, lent until its connection gives it back (`BodyLeases`); `kAbsent` if the file cannot be read; `kBusy` if every body the machine lends is still being sent.
   */
  [[nodiscard]] virtual OpenedBody OpenFirmwareConfig() = 0;

  /**
   * @brief Replaces the card's firmware settings, `config.txt`, whole, so the firmware reads the new text at the next start.
   * @param text The new file, which the route has checked: at most `kConfigBytesMax` bytes, with the layout a kernel install needs (`CardConfigReady()` in `interface/admin-kernel/kernel_place.hpp`).
   * @return A `200` reply once @p text is the file; otherwise the refusal, and then the old file stays.
   */
  [[nodiscard]] virtual TestApiReply ReplaceFirmwareConfig(std::string_view text) = 0;

  /**
   * @brief A file of a card's first start as it is now (`core/settings/first_start_files.hpp`), in a body of its own that no other answer is given while its connection reads it, so a check keeps the machine's own file before it runs a first start.
   * @param file The file, which the route has looked up by its name.
   * @return A body of the file's bytes, whose size is the file's size when this was called, lent until its connection gives it back (`BodyLeases`); `kAbsent` for a file the card does not hold or cannot open; `kBusy` if every body the machine lends is still being sent.
   */
  [[nodiscard]] virtual OpenedBody OpenFirstStartFile(FirstStartFile file) = 0;

  /**
   * @brief Replaces a file of a card's first start whole, or writes it where the card holds none, so the next start reads the new text.
   * @param file The file, which the route has looked up by its name.
   * @param text The new file, which the route has checked: at most `kFirstStartFileBytesMax` bytes; empty for an empty file.
   * @return A `200` reply once @p text is the file; otherwise the refusal, and then the old file stays.
   */
  [[nodiscard]] virtual TestApiReply ReplaceFirstStartFile(FirstStartFile file, std::string_view text) = 0;

  /**
   * @brief Removes a file of a card's first start, so the next start finds none: without the settings file it is a first start.
   * @param file The file, which the route has looked up by its name.
   * @return A `200` reply once the file is gone under every name a replacement leaves, also when it was already absent; otherwise the refusal.
   */
  [[nodiscard]] virtual TestApiReply RemoveFirstStartFile(FirstStartFile file) = 0;

  /**
   * @brief The claim code the machine shows on its screen while the admin has no password, so the test loop claims a test Pi as somebody at its screen would.
   * @return The code; `std::nullopt` while it shows none.
   */
  [[nodiscard]] virtual std::optional<std::string_view> ClaimCode() = 0;

  /**
   * @brief Starts a profile: every core records where it spends its time, and a recording stopped before is gone.
   * @param period_us The time between two samples of a core, in microseconds, from `profiler::kPeriodMinUs` to `profiler::kPeriodMaxUs`.
   * @return What came of it.
   */
  [[nodiscard]] virtual ProfileStart StartProfile(std::uint32_t period_us) = 0;

  /**
   * @brief Stops the profile, so its recording can be read.
   * @return What came of it, and with `ProfileStop::kStopped` the recording's figures.
   */
  [[nodiscard]] virtual ProfileStopped StopProfile() = 0;

  /**
   * @brief Hands the stopped recording over as the bytes a download sends.
   * @param recording Where the recording goes. It reads the machine's own records, which stay as they are until the next `StartProfile()`, so the caller starts none while it still reads.
   * @return `kOpened` once @p recording holds it; otherwise why not, and @p recording is as it was.
   */
  [[nodiscard]] virtual ProfileOpen OpenProfile(profiler::RecordingBytes &recording) = 0;

  /**
   * @brief Asks the emulator's core to hold the card for a while, as a long read of a disk image holds it, so the test loop can check that the machine keeps serving its network meanwhile.
   * @param ms How long, from `kCardHoldMsMin` to `kCardHoldMsMax` milliseconds, which the route has checked.
   * @return `true` once the hold is asked for, which the emulator's core takes at the NeXT's next tick; `false` while an earlier one is not taken yet, and then nothing changes.
   */
  [[nodiscard]] virtual bool HoldCard(std::uint32_t ms) = 0;

  /**
   * @brief Asks the core that writes the log file to wait before its next piece, as a write to a slow card makes it wait, so the test loop can check that the emulator's frames go on meanwhile.
   * @param ms How long, from `kLogHoldMsMin` to `kLogHoldMsMax` milliseconds, which the route has checked.
   * @return `true` once the hold is asked for, which the writer takes as it writes the next piece of the log; `false` while an earlier one is not taken yet, and then nothing changes.
   */
  [[nodiscard]] virtual bool HoldLog(std::uint32_t ms) = 0;

  /**
   * @brief Holds the admin's own task for a while, as a long request holds it, so the test loop can check that the admin takes connections again afterwards, whatever the clients that gave up meanwhile did to theirs.
   * @param ms How long, from `kAdminHoldMsMin` to `kAdminHoldMsMax` milliseconds, which the route has checked. The other tasks run meanwhile, the network's among them.
   */
  virtual void HoldAdmin(std::uint32_t ms) = 0;

  /**
   * @brief Has the next reset of the admin's start counter leave the count as it is, so the restart the route asks for next counts as a start the admin did not survive (`interface/admin-frame/start_guard.hpp`).
   *
   * The machine resets the count before every restart it is asked for, so
   * without this a check could never bring the count to `kStartsLimit` and
   * watch the admin stay off. Where no restart follows, the next reset is left
   * out all the same, whichever asks for it.
   *
   * @return The count of starts without proof that the machine holds now, which its next start reads and raises by one.
   */
  [[nodiscard]] virtual unsigned KeepStartsAtNextRestart() = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_TEST_TEST_MACHINE_HPP_
