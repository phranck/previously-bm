/**
 * @file test_routes.hpp
 * @brief The routes only a test build has: the screen, keys, the mouse, the test card, the log, removal of the Wi-Fi file, of the admin password, of a downloaded CD image, of a fetched system's disk and of a copy of a disk, the SHA-1 of a fetched system's disk, a test disk written under a system's name, the firmware settings read and replaced, the files of a card's first start read, replaced and removed, a profile started, stopped and handed over, a hold of the card by the emulator's core, a hold of the log file's writer, and a restart that keeps the admin's start counter.
 *
 * They let anyone signed in operate NeXTSTEP, so a release never has them
 * (`docs/adr/0007`). Every route needs a session; the
 * frame sees to that before the set is asked, but for the claim code, which
 * the test loop reads to claim a Pi that has no password yet. A new kernel goes on the card
 * through the route every build has (`KernelRoutes` in
 * `interface/admin-kernel/kernel_routes.hpp`).
 *
 * | Route                                 | What it does                                           |
 * |---------------------------------------|--------------------------------------------------------|
 * | `GET /api/test/screen`                | The screen as a binary PPM (`TestMachine::Screen()`).  |
 * | `GET /api/test/screen?slot=0`         | The cube's own display beside a NeXTdimension's picture, as a binary PPM (`TestMachine::CubeScreen()`); any other query is refused `400` with `test.screen-query`. |
 * | `POST /api/test/key?usage&pressed`    | A key (`TestMachine::Key()`).                          |
 * | `POST /api/test/mouse?dx&dy&buttons`  | The mouse (`TestMachine::Mouse()`).                    |
 * | `POST /api/test/card?show`            | The test card (`TestMachine::Card()`).                 |
 * | `POST /api/test/remove-wifi`          | Removes the Wi-Fi file (`TestMachine::RemoveWifi()`).  |
 * | `POST /api/test/remove-password`      | Removes the admin password (`TestMachine::RemovePassword()`). |
 * | `POST /api/test/remove-disc?name`     | Deletes a downloaded CD image (`TestMachine::RemoveDisc()`). |
 * | `POST /api/test/remove-system?name`   | Deletes the disk a fetch of a system wrote (`TestMachine::RemoveSystem()`). |
 * | `GET /api/test/system-digest?name&from` | `{"read":N,"of":M}`, and `"sha1"` once whole, the disk a fetch of a system wrote read back from the card a part at a time (`TestMachine::DigestSystem()`). |
 * | `POST /api/test/remove-backup?name`   | Deletes a copy from the folder of copies (`TestMachine::RemoveBackup()`). |
 * | `POST /api/test/make-disk?name`       | Writes a test disk under a system's own name (`TestMachine::MakeDisk()`). |
 * | `GET /api/test/log`                   | The log as plain text (`TestMachine::OpenLog()`).      |
 * | `GET /api/test/claim-code`            | `{"code":"..."}`, the claim code the screen shows (`TestMachine::ClaimCode()`); without a session. |
 * | `GET /api/test/firmware-config`       | The card's `config.txt` as plain text (`TestMachine::OpenFirmwareConfig()`). |
 * | `POST /api/test/firmware-config`      | Replaces `config.txt` with the body (`TestMachine::ReplaceFirmwareConfig()`). |
 * | `GET /api/test/first-start-file?name` | A file of a card's first start as plain text (`TestMachine::OpenFirstStartFile()`). |
 * | `POST /api/test/first-start-file?name` | Replaces that file with the body (`TestMachine::ReplaceFirstStartFile()`). |
 * | `POST /api/test/remove-first-start-file?name` | Removes that file (`TestMachine::RemoveFirstStartFile()`). |
 * | `POST /api/test/profile-start?period_us` | Starts a profile, in place of a stopped one (`TestMachine::StartProfile()`). |
 * | `POST /api/test/profile-stop`         | Stops the profile and answers its figures (`TestMachine::StopProfile()`). |
 * | `GET /api/test/profile`               | The stopped recording as `application/octet-stream` (`TestMachine::OpenProfile()`). |
 * | `POST /api/test/card-hold?ms`         | Has the emulator's core hold the card for `ms` milliseconds (`TestMachine::HoldCard()`). |
 * | `POST /api/test/log-hold?ms`          | Has the core that writes the log file wait `ms` milliseconds before its next piece (`TestMachine::HoldLog()`). |
 * | `POST /api/test/admin-hold?ms`        | Holds the admin's own task for `ms` milliseconds, then answers (`TestMachine::HoldAdmin()`). |
 * | `POST /api/test/restart-keeping-starts` | `{"starts":N}`, then restarts the machine with the admin's start counter kept (`TestMachine::KeepStartsAtNextRestart()`). |
 *
 * `period_us` is the time between two samples of a core in microseconds: up
 * to six decimal digits, from `profiler::kPeriodMinUs` to
 * `profiler::kPeriodMaxUs`, and `profiler::kPeriodDefaultUs` where the query
 * is empty. A stop answers `{"period_us":1000,"seconds_held":12.345,
 * "bytes":1048576,"cores":[{"bytes_written":262144,"records_overwritten":0}]}`,
 * with one object for each core. The recording is read from the machine's own
 * records (`profiler::RecordingBytes`), so one download goes out at a time
 * (`kTestProfilesLent`), and no profile starts while it does. Each refusal has
 * its reason:
 *
 * | Status | Reason                       | When                                                        |
 * |--------|------------------------------|-------------------------------------------------------------|
 * | `400`  | `test.profile-body`          | A request of the three with a body.                          |
 * | `400`  | `test.profile-query`         | A query with another key than `period_us` or more than one parameter, and any query to `profile-stop` and `profile`. |
 * | `400`  | `test.profile-period`        | A `period_us` that is no such number, or one the machine does not sample at. |
 * | `409`  | `test.profile-recording`     | A start, or a download, while a recording runs.              |
 * | `409`  | `test.profile-downloading`   | A start while a download goes out.                           |
 * | `409`  | `test.profile-not-recording` | A stop while no recording runs.                              |
 * | `404`  | `test.no-profile`            | A download before the first recording.                       |
 * | `503`  | `test.profile-no-memory`     | A start the machine has no memory for.                       |
 * | `503`  | `test.profile-core-silent`   | A start or a stop that a core did not answer.                |
 * | `503`  | `kReasonBodiesBusy`          | A download while another goes out.                           |
 *
 * A removal of the admin password deletes the password file. The admin
 * reads that file at each request, so the machine has no password from that
 * moment and shows the claim code its last start drew, unless a claim since
 * that start spent it, and a check claims it as a new owner would. Sessions
 * open before it stay open until a password is set again. It takes neither a
 * body nor a query. The refusals:
 *
 * | Status | Reason                        | When                                                       |
 * |--------|-------------------------------|------------------------------------------------------------|
 * | `400`  | `test.remove-password-input`  | A body or a query.                                         |
 * | `503`  | the machine's reason          | A file the card would not delete.                          |
 *
 * A removal of a disc deletes one file of the folder the software catalog
 * downloads its CD images into, `/disks/discs` on the Pi, so a check leaves
 * no image it downloaded. `name` is the file's name, decoded as a form
 * writes it (`http::FormDecoded()`). The refusals:
 *
 * | Status | Reason                    | When                                                           |
 * |--------|---------------------------|----------------------------------------------------------------|
 * | `400`  | `test.remove-disc-query`  | A body, or a query of another parameter than one `name`.       |
 * | `400`  | `test.remove-disc-name`   | An empty name, one with `/` or `\`, and one with `..`.         |
 * | `404`  | `test.no-disc`            | A name the folder holds no file of.                            |
 * | `503`  | `test.disc-not-removed`   | A file the card would not delete.                              |
 *
 * A removal of a system deletes the disk a fetch of it wrote,
 * `/disks/<identifier>.dd` (`NamedDiskPath()`), so a check that fetched a
 * system leaves the card as it found it. The admin of a release has no route
 * that deletes a system. `name` is the system's identifier, such as
 * `nextstep-2.2`, decoded as for a disc. The refusals:
 *
 * | Status | Reason                      | When                                                         |
 * |--------|-----------------------------|--------------------------------------------------------------|
 * | `400`  | `test.remove-system-query`  | A body, or a query of another parameter than one `name`.     |
 * | `400`  | `test.remove-system-name`   | A name that is no known system's identifier (`FindSystem()`). |
 * | `404`  | `test.no-system`            | A system whose fetched disk the card does not hold.          |
 * | `409`  | `test.system-in-a-drive`    | A disk in one of the NeXT's drives, which stays.             |
 * | `503`  | `test.system-not-removed`   | A disk the card would not delete.                            |
 *
 * A digest of a system reads the disk a fetch of it wrote,
 * `/disks/<identifier>.dd`, back from the card, at most
 * `kDigestBytesPerAsk` an ask, so the admin answers other requests between
 * two asks. Each answer says how many of the disk's bytes are read, `read`,
 * and its size, `of`; the answer of the ask that reads the last of them adds
 * its SHA-1 in forty lowercase hexadecimal digits, `sha1`, so a check compares
 * the unpacked disk with the one its archive was made from. `from` is `0` to
 * start anew and the `read` of the answer before to go on. The disk is read
 * through the disk routes' copy, so a check asks only once its fetch is done
 * and while no copy runs. `name` is the system's identifier, decoded as for a
 * disc. The refusals:
 *
 * | Status | Reason                      | When                                                         |
 * |--------|-----------------------------|--------------------------------------------------------------|
 * | `400`  | `test.system-digest-query`  | A body, or a query of other parameters than one `name` and one `from` of decimal digits. |
 * | `400`  | `test.system-digest-name`   | A name that is no known system's identifier (`FindSystem()`). |
 * | `404`  | `test.no-system`            | A system whose fetched disk the card does not hold.          |
 * | `409`  | `test.system-digest-from`   | A `from` other than `0` and where the reading of that system stands; nothing is read. |
 * | `503`  | `test.system-unreadable`    | A disk the card failed to read whole; the reading ends.      |
 *
 * A removal of a copy deletes one file of the folder of copies,
 * `/disks/backups` (`kBackupsPath`), so a check that backed a disk up leaves
 * the card as it found it. The admin of a release has no route that deletes a
 * copy. `name` is the file's name, decoded as for a disc. The refusals:
 *
 * | Status | Reason                      | When                                                         |
 * |--------|-----------------------------|--------------------------------------------------------------|
 * | `400`  | `test.remove-backup-query`  | A body, or a query of another parameter than one `name`.     |
 * | `400`  | `test.remove-backup-name`   | An empty name, one with `/` or `\`, and one with `..`.       |
 * | `404`  | `test.no-backup`            | A name the folder holds no file of.                          |
 * | `409`  | `test.backup-in-a-drive`    | A copy in one of the NeXT's drives, which stays.             |
 * | `503`  | `test.backup-not-removed`   | A copy the card would not delete.                            |
 *
 * A test disk is `kTestDiskBytes` zeros under a system's own name,
 * `/disks/<identifier>.dd` (`MakeTestDisk()` in `test_disk.hpp`), so a check
 * can copy, insert and restore a disk that is none of the owner's, and
 * `remove-system` deletes it again. The admin of a release has no route that
 * writes one. `name` is the system's identifier, decoded as for a disc. The
 * disk is written as the target of the disk routes' copy, so a check asks for
 * it only while no copy runs. The refusals:
 *
 * | Status | Reason                      | When                                                         |
 * |--------|-----------------------------|--------------------------------------------------------------|
 * | `400`  | `test.make-disk-query`      | A body, or a query of another parameter than one `name`.     |
 * | `400`  | `test.make-disk-name`       | A name that is no known system's identifier (`FindSystem()`). |
 * | `409`  | `test.disk-present`         | A card with a file under the system's name, or with the folder its archive unpacks into; nothing changes. |
 * | `503`  | `test.disk-not-made`        | A disk the card would not take; nothing of it is left.       |
 *
 * A new `config.txt` is the request's body, at most `kConfigBytesMax` bytes,
 * with the layout a kernel install needs (`CardConfigReady()` in
 * `interface/admin-kernel/kernel_place.hpp`), so the test loop leaves no card
 * that takes no kernel. The Pi replaces the file through
 * `card::WriteReplaced()`, whose two renames leave no `config.txt` for a
 * moment: a power cut then leaves `config.txt.old` on the card, and the
 * firmware starts nothing until it has its old name again. The refusals:
 *
 * | Status | Reason                             | When                                                   |
 * |--------|------------------------------------|--------------------------------------------------------|
 * | `400`  | `test.firmware-config-query`       | Either request with a query.                           |
 * | `400`  | `test.firmware-config-body`        | A `GET` with a body.                                   |
 * | `413`  | `kReasonTooLarge`                  | A body of more than `kConfigBytesMax` bytes.           |
 * | `400`  | `test.firmware-config-not-ready`   | A body without that layout, an empty one among them.   |
 * | `503`  | `test.firmware-config-unreadable`  | A `GET` of a file the card cannot open.                |
 * | `503`  | `kReasonBodiesBusy`                | A `GET` while every body of the machine is lent.       |
 * | `503`  | the machine's reason               | A file the card could not write; the old one stays.    |
 *
 * The files of a card's first start are the four in the card's root that
 * decide what it does (`core/settings/first_start_files.hpp`): `user-data`
 * and `network-config`, which Raspberry Pi Imager writes, `cmdline.txt`, and
 * the settings file, `previously.cfg`, without which a start is a first
 * start. A check keeps the machine's own four, writes those of the first
 * start it wants, restarts, and puts the machine's own back, so it needs
 * nobody at the machine. The admin of a release has no route that reads or
 * writes them, the settings file apart (`/api/file/settings`). `name` is the
 * file's name, decoded as for a disc, and names exactly one of the four, so
 * no request reaches another file. A new file is the request's body, at most
 * `kFirstStartFileBytesMax` bytes, and an empty body writes an empty file.
 * The answers hold what the card holds: a Wi-Fi password in `network-config`
 * and a password hash in `user-data` among it, which is one more reason a
 * release has none of these routes. The refusals:
 *
 * | Status | Reason                              | When                                                  |
 * |--------|-------------------------------------|-------------------------------------------------------|
 * | `400`  | `test.first-start-file-query`       | A query of another parameter than one `name`, and a `GET` or a removal with a body. |
 * | `400`  | `test.first-start-file-name`        | A name that is none of the four (`FindFirstStartFile()`). |
 * | `404`  | `test.no-first-start-file`          | A `GET` of a file the card does not hold or cannot open. |
 * | `413`  | `kReasonTooLarge`                   | A body of more than `kFirstStartFileBytesMax` bytes.  |
 * | `503`  | `kReasonBodiesBusy`                 | A `GET` while every body of the machine is lent.      |
 * | `503`  | the machine's reason                | A file the card could not write, and then the old one stays, or could not remove. |
 *
 * A hold of the card has the emulator's core take the card's lock at its next
 * wait and keep it for `ms` milliseconds, as a long read of a disk image keeps
 * it, so the test loop can check that the Pi answers on its network
 * meanwhile. `ms` is one to four decimal digits, from `kCardHoldMsMin` to
 * `kCardHoldMsMax`. The refusals:
 *
 * | Status | Reason                    | When                                                           |
 * |--------|---------------------------|----------------------------------------------------------------|
 * | `400`  | `test.card-hold-query`    | A body, or a query of another parameter than one `ms`.         |
 * | `400`  | `test.card-hold-ms`       | An `ms` that is no such number.                                |
 * | `409`  | `test.card-hold-pending`  | A hold while the emulator's core has not taken the one before. |
 *
 * A hold of the log's writer has the core that writes the log file wait for
 * `ms` milliseconds before it writes the next piece of the log to the file, as
 * a write to a slow card makes it wait, so the test loop can check that the
 * emulator's frames go on meanwhile. The hold is taken once a line is logged
 * after it. `ms` is one to four decimal digits, from `kLogHoldMsMin` to
 * `kLogHoldMsMax`. The refusals:
 *
 * | Status | Reason                   | When                                                            |
 * |--------|--------------------------|-----------------------------------------------------------------|
 * | `400`  | `test.log-hold-query`    | A body, or a query of another parameter than one `ms`.          |
 * | `400`  | `test.log-hold-ms`       | An `ms` that is no such number.                                 |
 * | `409`  | `test.log-hold-pending`  | A hold while the writer has not taken the one before.           |
 *
 * A hold of the admin holds the task that answers the admin's requests for
 * `ms` milliseconds before it answers this one, as a long request holds it,
 * while the network goes on taking connections into the listening socket's
 * backlog. So the test loop can check that the admin takes connections again
 * once the hold ends, after clients that gave up meanwhile reset or closed
 * theirs. `ms` is one to six decimal digits, from `kAdminHoldMsMin` to
 * `kAdminHoldMsMax`. The refusals:
 *
 * | Status | Reason                    | When                                                   |
 * |--------|---------------------------|--------------------------------------------------------|
 * | `400`  | `test.admin-hold-query`   | A body, or a query of another parameter than one `ms`. |
 * | `400`  | `test.admin-hold-ms`      | An `ms` that is no such number.                        |
 *
 * A restart that keeps the start counter lets a check bring the count of the
 * admin's starts without proof to `kStartsLimit` and watch the next boot
 * leave the admin off (`interface/admin-frame/start_guard.hpp`). It answers
 * the count the machine holds before the restart, which the next boot raises
 * by one, and then restarts as `POST /api/reboot` does, with the NeXT asked
 * to switch itself off first (`PowerAction::kRestart`). A query or a body is
 * refused `400` with `test.restart-keeping-starts-query`, and nothing
 * restarts.
 *
 * Each screenshot and each log goes out in a body of its own, lent until its
 * connection is done with it (`BodyLeases`): a screenshot in one of
 * `kTestScreensLent` copies, since the capture's buffer is written over by
 * the next picture taken, a log in one the machine lends. A request that
 * finds every body of its kind lent is answered `503` with
 * `kReasonBodiesBusy`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_TEST_TEST_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_TEST_TEST_ROUTES_HPP_

#include "core/profiler/recording_bytes.hpp"
#include "interface/admin-frame/body_leases.hpp"
#include "interface/admin-frame/body_source.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-test/test_machine.hpp"

#include <optional>
#include <string_view>

namespace prvsly::admin {

/// How many screenshots go out at once: `2`. Each is a copy of the capture's PPM, megabytes for a NeXT's screen, kept for the next once it is out; a third request while two still go out is answered `503` with `kReasonBodiesBusy`.
inline constexpr std::size_t kTestScreensLent = 2;

/// How many downloads of a recording go out at once: `1`. A recording is read from the machine's own records, megabytes of them, and a second request while one still goes out is answered `503` with `kReasonBodiesBusy`.
inline constexpr std::size_t kTestProfilesLent = 1;

/** @brief The set of routes of a test build. */
class TestRoutes final : public Routes {
public:
  /**
   * @brief The routes over a machine.
   * @param machine What the routes drive; it outlives the set.
   */
  explicit TestRoutes(TestMachine &machine) : m_pMachine(&machine) {}

  /**
   * @brief Which routes the set has.
   * @param method The method.
   * @param path The path.
   * @return `kPublic` for `GET /api/test/claim-code`, `kSession` for the other routes in the table of the file; `kNone` for any other path and for another method on one of them.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Answers a route of the set.
   * @param request The request.
   * @param answer Where the answer goes: `{"ok":true}`, the screen, the log or a recording as a body, a disk's SHA-1, a stopped recording's figures, the count of starts before a restart, or a refusal with its reason.
   */
  void Handle(const Request &request, Answer &answer) override;

private:
  /**
   * @brief Answers with a reply of the machine.
   * @param reply The reply; a `200` becomes `{"ok":true}`, any other status a refusal that names `TestApiReply::Reason()`.
   * @param answer Where the answer goes.
   */
  static void Respond(const TestApiReply &reply, Answer &answer);

  /**
   * @brief Answers `POST /api/test/remove-password`.
   * @param request The request, which may have neither a body nor a query.
   * @param answer Where the answer goes: `{"ok":true}` once the file is gone, or a refusal of the file's table.
   */
  void RemovePassword(const Request &request, Answer &answer);

  /**
   * @brief Answers `POST /api/test/remove-disc?name`.
   * @param request The request, whose query is one `name` and which has no body.
   * @param answer Where the answer goes: `{"ok":true}` once the image is gone, or a refusal of the file's table.
   */
  void RemoveDisc(const Request &request, Answer &answer);

  /**
   * @brief Answers `POST /api/test/remove-system?name`.
   * @param request The request, whose query is one `name` and which has no body.
   * @param answer Where the answer goes: `{"ok":true}` once the disk is gone, or a refusal of the file's table.
   */
  void RemoveSystem(const Request &request, Answer &answer);

  /**
   * @brief Answers `GET /api/test/system-digest?name&from`.
   * @param request The request, whose query is one `name` and one `from` and which has no body.
   * @param answer Where the answer goes: `{"read":N,"of":M}`, with `"sha1"` once the disk is read whole, or a refusal of the file's table.
   */
  void DigestSystem(const Request &request, Answer &answer);

  /**
   * @brief Answers `POST /api/test/remove-backup?name`.
   * @param request The request, whose query is one `name` and which has no body.
   * @param answer Where the answer goes: `{"ok":true}` once the copy is gone, or a refusal of the file's table.
   */
  void RemoveBackup(const Request &request, Answer &answer);


  /**
   * @brief Answers `POST /api/test/make-disk?name`.
   * @param request The request, whose query is one `name` and which has no body.
   * @param answer Where the answer goes: `{"ok":true}` once the disk is whole under the system's name, or a refusal of the file's table.
   */
  void MakeDisk(const Request &request, Answer &answer);

  /**
   * @brief Answers `GET /api/test/screen[?slot=0]`.
   * @param query The request's query: empty for the screen the console shows, `slot=0` for the cube's own display.
   * @param answer Where the answer goes: the picture as a body, `400` with `test.screen-query` for any other query, or the machine's refusal.
   */
  void ShowScreen(std::string_view query, Answer &answer);

  /**
   * @brief Answers `GET /api/test/claim-code`: `{"code":"..."}`, or `404` with `test.no-claim-code` while the machine shows none.
   * @param answer Where the answer goes.
   */
  void ShowClaimCode(Answer &answer);

  /**
   * @brief Answers `GET /api/test/log`.
   * @param answer Where the answer goes.
   */
  void ShowLog(Answer &answer);

  /**
   * @brief Answers `POST /api/test/profile-start`.
   * @param request The request, whose query may name `period_us`.
   * @param answer Where the answer goes: `{"ok":true}` once every core records, or a refusal of the file's table.
   */
  void StartProfile(const Request &request, Answer &answer);

  /**
   * @brief Answers `POST /api/test/profile-stop`.
   * @param request The request.
   * @param answer Where the answer goes: the stopped recording's figures, or a refusal of the file's table.
   */
  void StopProfile(const Request &request, Answer &answer);

  /**
   * @brief Answers `GET /api/test/profile`.
   * @param request The request.
   * @param answer Where the answer goes: the stopped recording as its body, or a refusal of the file's table.
   */
  void ShowProfile(const Request &request, Answer &answer);


  /**
   * @brief Answers `GET /api/test/firmware-config`.
   * @param request The request, which may have neither a query nor a body.
   * @param answer Where the answer goes: the file as its body, or a refusal of the file's table.
   */
  void ShowFirmwareConfig(const Request &request, Answer &answer);

  /**
   * @brief Answers `POST /api/test/firmware-config`.
   * @param request The request, whose body is the new file and which may have no query.
   * @param answer Where the answer goes: `{"ok":true}` once the body is the file, or a refusal of the file's table.
   */
  void ReplaceFirmwareConfig(const Request &request, Answer &answer);

  /**
   * @brief The file of a card's first start a request names, or the refusal of the request.
   * @param request The request, whose query is one `name`.
   * @param takes_body Whether the route takes a body: `true` for a replacement, `false` for a `GET` and a removal.
   * @param answer Where the refusal goes where the request is none to take: `400` with `test.first-start-file-query` for a query of another parameter than one `name` and for a body the route does not take, `400` with `test.first-start-file-name` for a name that is none of the four.
   * @return The file; `std::nullopt` once the request is refused.
   */
  static std::optional<FirstStartFile> FirstStartFileAsked(const Request &request, bool takes_body, Answer &answer);

  /**
   * @brief Answers `GET /api/test/first-start-file?name`.
   * @param request The request, whose query is one `name` and which has no body.
   * @param answer Where the answer goes: the file as its body, or a refusal of the file's table.
   */
  void ShowFirstStartFile(const Request &request, Answer &answer);

  /**
   * @brief Answers `POST /api/test/first-start-file?name`.
   * @param request The request, whose query is one `name` and whose body is the new file.
   * @param answer Where the answer goes: `{"ok":true}` once the body is the file, or a refusal of the file's table.
   */
  void ReplaceFirstStartFile(const Request &request, Answer &answer);

  /**
   * @brief Answers `POST /api/test/remove-first-start-file?name`.
   * @param request The request, whose query is one `name` and which has no body.
   * @param answer Where the answer goes: `{"ok":true}` once the file is gone, also when the card held none, or a refusal of the file's table.
   */
  void RemoveFirstStartFile(const Request &request, Answer &answer);

  /**
   * @brief Answers `POST /api/test/card-hold?ms`.
   * @param request The request, whose query is one `ms` and which has no body.
   * @param answer Where the answer goes: `{"ok":true}` once the hold is asked for, or a refusal of the file's table.
   */
  void HoldCard(const Request &request, Answer &answer);

  /**
   * @brief Answers `POST /api/test/log-hold?ms`.
   * @param request The request, whose query is one `ms` and which has no body.
   * @param answer Where the answer goes: `{"ok":true}` once the hold is asked for, or a refusal of the file's table.
   */
  void HoldLog(const Request &request, Answer &answer);

  /**
   * @brief Answers `POST /api/test/admin-hold?ms`.
   * @param request The request, whose query is one `ms` and which has no body.
   * @param answer Where the answer goes: `{"ok":true}` once the hold is over, or a refusal of the file's table.
   */
  void HoldAdmin(const Request &request, Answer &answer);

  /**
   * @brief Answers `POST /api/test/restart-keeping-starts`.
   * @param request The request, which may have neither a query nor a body.
   * @param answer Where the answer goes: `{"starts":N}` with the count the machine holds now and a restart once it is out (`PowerAction::kRestart`), or a refusal of the file's table and no restart.
   */
  void RestartKeepingStarts(const Request &request, Answer &answer);

  TestMachine *m_pMachine;               ///< What the routes drive; never null.
  BodyLeases<HeldBytesBody, kTestScreensLent> m_Screens;  ///< The screenshots still going out, each a copy of the capture's PPM; none lent at the start.
  BodyLeases<profiler::RecordingBytes, kTestProfilesLent> m_Profiles;  ///< The recording's download while it goes out, read from the machine's own records; not lent at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_TEST_TEST_ROUTES_HPP_
