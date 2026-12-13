/**
 * @file test_routes.cpp
 * @brief The routes only a test build has: see `test_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-test/test_routes.hpp"

#include "core/numbers/whole_number.hpp"
#include "core/profiler/recording.hpp"
#include "core/settings/first_start_files.hpp"
#include "core/text/hex_text.hpp"
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-frame/platform.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/query.hpp"
#include "interface/admin-http/request_head.hpp"
#include "interface/admin-http/response_head.hpp"
#include "interface/admin-kernel/kernel_place.hpp"
#include "interface/admin-kernel/prefix_switch.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace prvsly::admin {

namespace {

constexpr std::string_view kPathScreen = "/api/test/screen";  ///< `GET`: the screen.
constexpr std::string_view kPathKey = "/api/test/key";        ///< `POST`: a key.
constexpr std::string_view kPathMouse = "/api/test/mouse";    ///< `POST`: the mouse.
constexpr std::string_view kPathCard = "/api/test/card";      ///< `POST`: the test card.
constexpr std::string_view kPathRemoveWifi = "/api/test/remove-wifi";  ///< `POST`: removes the Wi-Fi file.
constexpr std::string_view kPathRemovePassword = "/api/test/remove-password";  ///< `POST`: removes the machine's admin password, so it shows the claim code of its last start at once.
constexpr std::string_view kPathRemoveDisc = "/api/test/remove-disc";  ///< `POST`: deletes a downloaded CD image.
constexpr std::string_view kPathRemoveSystem = "/api/test/remove-system";  ///< `POST`: deletes the disk a fetch of a system wrote.
constexpr std::string_view kPathSystemDigest = "/api/test/system-digest";  ///< `GET`: the SHA-1 of the disk a fetch of a system wrote.
constexpr std::string_view kPathRemoveBackup = "/api/test/remove-backup";  ///< `POST`: deletes a copy from the folder of copies.
constexpr std::string_view kPathMakeDisk = "/api/test/make-disk";  ///< `POST`: writes a test disk under a system's own name.
constexpr std::string_view kPathLog = "/api/test/log";        ///< `GET`: the log.
constexpr std::string_view kPathClaimCode = "/api/test/claim-code";  ///< `GET`: the claim code the screen shows.
constexpr std::string_view kPathProfileStart = "/api/test/profile-start";  ///< `POST`: starts a profile.
constexpr std::string_view kPathProfileStop = "/api/test/profile-stop";    ///< `POST`: stops the profile.
constexpr std::string_view kPathProfile = "/api/test/profile";             ///< `GET`: the stopped recording.
constexpr std::string_view kPathFirmwareConfig = "/api/test/firmware-config";  ///< `GET`: the card's `config.txt`; `POST`: replaces it.
constexpr std::string_view kPathFirstStartFile = "/api/test/first-start-file";  ///< `GET`: a file of a card's first start; `POST`: replaces it.
constexpr std::string_view kPathRemoveFirstStartFile = "/api/test/remove-first-start-file";  ///< `POST`: removes a file of a card's first start.
constexpr std::string_view kPathCardHold = "/api/test/card-hold";          ///< `POST`: has the emulator's core hold the card.
constexpr std::string_view kPathLogHold = "/api/test/log-hold";            ///< `POST`: has the core that writes the log file wait before its next piece.
constexpr std::string_view kPathAdminHold = "/api/test/admin-hold";        ///< `POST`: holds the admin's own task before it answers.
constexpr std::string_view kPathRestartKeepingStarts = "/api/test/restart-keeping-starts";  ///< `POST`: restarts the machine with the admin's start counter kept.
constexpr std::string_view kKeySlot = "slot";                 ///< The key of the NeXT's slot whose display a screenshot shows, in its query.
constexpr std::string_view kCubeSlot = "0";                   ///< The one `slot` a screenshot takes: `0`, the cube's own display beside a NeXTdimension's picture.
constexpr std::string_view kKeyCode = "code";                 ///< The key of the claim code in its answer.
constexpr std::string_view kKeyStarts = "starts";             ///< The key of the count of starts without proof, in the answer of a restart that keeps it.
constexpr std::string_view kKeySha1 = "sha1";                 ///< The key of a disk's SHA-1, in the answer of a digest that read the whole disk.
constexpr std::string_view kKeyFrom = "from";                 ///< The key of where a digest's reading goes on from, in its query.
constexpr std::string_view kKeyRead = "read";                 ///< The key of the disk's bytes a digest read so far, in its answer.
constexpr std::string_view kKeyOf = "of";                     ///< The key of the disk's size, in a digest's answer.
constexpr std::string_view kKeyName = "name";                 ///< The key of what a removal removes, a test disk is made for, or a file of a card's first start is asked by, in its query: the image's file name for a disc or a copy, the system's identifier for a system and a test disk, the file's name for a file of the first start.
constexpr std::string_view kKeyPeriodUs = "period_us";        ///< The key of the time between two samples, in the query of a start and in a stop's answer.
constexpr std::string_view kKeyMs = "ms";                     ///< The key of how long the card, the log file's writer or the admin is held, in the query of a hold.
constexpr std::string_view kKeySecondsHeld = "seconds_held";  ///< The key of the seconds a stopped recording holds, in a stop's answer.
constexpr std::string_view kKeyBytes = "bytes";               ///< The key of a stopped recording's size, in a stop's answer.
constexpr std::string_view kKeyCores = "cores";               ///< The key of the cores' figures, in a stop's answer.
constexpr std::string_view kKeyBytesWritten = "bytes_written";  ///< The key of the bytes a core wrote, in a core's figures.
constexpr std::string_view kKeyRecordsOverwritten = "records_overwritten";  ///< The key of the records that gave way to newer ones, in a core's figures.

constexpr std::string_view kTypeScreen = "image/x-portable-pixmap";  ///< The content type of the screen.
constexpr std::string_view kTypeText = "text/plain; charset=utf-8";  ///< The content type of the log, of the firmware settings and of a file of a card's first start.
constexpr std::string_view kTypeProfile = "application/octet-stream";  ///< The content type of a recording.

/// What stands between two parameters of a query: `&`. The profile's routes take one parameter at most.
constexpr char kParameterSeparator = '&';
/// The characters that separate the steps of a path, on the card and in any other system: `/` and `\`. The name of a disc or a copy holds neither, so it names a file in its folder and nothing outside it.
constexpr std::string_view kPathSeparators = "/\\";
/// The step that leads to a folder's parent: `..`. The name of a disc or a copy holds none.
constexpr std::string_view kParentStep = "..";
/// The most digits a `period_us` is written with: `6`, as many as `profiler::kPeriodMaxUs` has.
constexpr std::size_t kPeriodDigitsMax = 6;
/// The most digits an `ms` of a hold is written with: `4`, as many as `kCardHoldMsMax` and `kLogHoldMsMax` have.
constexpr std::size_t kHoldDigitsMax = 4;
/// The most digits an `ms` of a hold of the admin is written with: `6`, as many as `kAdminHoldMsMax` has.
constexpr std::size_t kAdminHoldDigitsMax = 6;
/// The places after the point of `seconds_held`: `3`, down to a millisecond.
constexpr unsigned kSecondsHeldPlaces = 3;

/// The reason of a screenshot whose query is anything but one `slot=0`: answered `400`.
constexpr std::string_view kReasonScreenQuery = "test.screen-query";
/// The reason of a machine that shows no claim code: answered `404`.
constexpr std::string_view kReasonNoClaimCode = "test.no-claim-code";
/// The reason of a log that cannot be read: answered `503`.
constexpr std::string_view kReasonLogUnreadable = "test.log-unreadable";
/// The reason of a removal of the admin password with a body or a query, which it takes neither of: answered `400`.
constexpr std::string_view kReasonRemovePasswordInput = "test.remove-password-input";
/// The reason of a removal of a disc with a body, or with a query of another parameter than one `name`: answered `400`.
constexpr std::string_view kReasonRemoveDiscQuery = "test.remove-disc-query";
/// The reason of a disc's name that is empty, holds a path separator, or holds `..`: answered `400`.
constexpr std::string_view kReasonRemoveDiscName = "test.remove-disc-name";
/// The reason of a removal of a disc the folder does not hold: answered `404`.
constexpr std::string_view kReasonNoDisc = "test.no-disc";
/// The reason of a disc the card would not delete: answered `503`.
constexpr std::string_view kReasonDiscNotRemoved = "test.disc-not-removed";
/// The reason of a removal of a system with a body, or with a query of another parameter than one `name`: answered `400`.
constexpr std::string_view kReasonRemoveSystemQuery = "test.remove-system-query";
/// The reason of a name that is no known system's identifier (`FindSystem()`): answered `400`.
constexpr std::string_view kReasonRemoveSystemName = "test.remove-system-name";
/// The reason of a removal of a system whose fetched disk the card does not hold: answered `404`.
constexpr std::string_view kReasonNoSystem = "test.no-system";
/// The reason of a removal of a system whose disk is in one of the NeXT's drives: answered `409`.
constexpr std::string_view kReasonSystemInADrive = "test.system-in-a-drive";
/// The reason of a system's disk the card would not delete: answered `503`.
constexpr std::string_view kReasonSystemNotRemoved = "test.system-not-removed";
/// The reason of a digest of a system with a body, or with a query of other parameters than one `name` and one `from` of decimal digits: answered `400`.
constexpr std::string_view kReasonSystemDigestQuery = "test.system-digest-query";
/// The reason of a digest that goes on from another place than where the reading of that system stands: answered `409`.
constexpr std::string_view kReasonSystemDigestFrom = "test.system-digest-from";
/// The reason of a digest of a name that is no known system's identifier (`FindSystem()`): answered `400`.
constexpr std::string_view kReasonSystemDigestName = "test.system-digest-name";
/// The reason of a system's disk the card failed to read whole: answered `503`.
constexpr std::string_view kReasonSystemUnreadable = "test.system-unreadable";
/// The reason of a removal of a copy with a body, or with a query of another parameter than one `name`: answered `400`.
constexpr std::string_view kReasonRemoveBackupQuery = "test.remove-backup-query";
/// The reason of a copy's name that is empty, holds a path separator, or holds `..`: answered `400`.
constexpr std::string_view kReasonRemoveBackupName = "test.remove-backup-name";
/// The reason of a removal of a copy the folder of copies does not hold: answered `404`.
constexpr std::string_view kReasonNoBackup = "test.no-backup";
/// The reason of a removal of a copy that is in one of the NeXT's drives: answered `409`.
constexpr std::string_view kReasonBackupInADrive = "test.backup-in-a-drive";
/// The reason of a copy the card would not delete: answered `503`.
constexpr std::string_view kReasonBackupNotRemoved = "test.backup-not-removed";
/// The reason of a test disk asked for with a body, or with a query of another parameter than one `name`: answered `400`.
constexpr std::string_view kReasonMakeDiskQuery = "test.make-disk-query";
/// The reason of a test disk for a name that is no known system's identifier (`FindSystem()`): answered `400`.
constexpr std::string_view kReasonMakeDiskName = "test.make-disk-name";
/// The reason of a test disk for a system the card has a disk of already, under its name or in the folder its archive unpacks into: answered `409`.
constexpr std::string_view kReasonDiskPresent = "test.disk-present";
/// The reason of a test disk the card would not take: answered `503`.
constexpr std::string_view kReasonDiskNotMade = "test.disk-not-made";
/// The reason of a request of the profile's routes with a body, which none of them takes: answered `400`.
constexpr std::string_view kReasonProfileBody = "test.profile-body";
/// The reason of a query the route does not take, any at all for a stop and a download: answered `400`.
constexpr std::string_view kReasonProfileQuery = "test.profile-query";
/// The reason of a `period_us` that is no period (`PeriodOf()`), or one the machine does not sample at: answered `400`.
constexpr std::string_view kReasonProfilePeriod = "test.profile-period";
/// The reason of a start, or a download, while a recording runs: answered `409`.
constexpr std::string_view kReasonProfileRecording = "test.profile-recording";
/// The reason of a start while a download goes out: answered `409`.
constexpr std::string_view kReasonProfileDownloading = "test.profile-downloading";
/// The reason of a stop while no recording runs: answered `409`.
constexpr std::string_view kReasonProfileNotRecording = "test.profile-not-recording";
/// The reason of a download before the first recording: answered `404`.
constexpr std::string_view kReasonNoProfile = "test.no-profile";
/// The reason of a start the machine has no memory for: answered `503`.
constexpr std::string_view kReasonProfileNoMemory = "test.profile-no-memory";
/// The reason of a start or a stop that a core did not answer: answered `503`.
constexpr std::string_view kReasonProfileCoreSilent = "test.profile-core-silent";
/// The reason of a request for the firmware settings with a query, which neither takes: answered `400`.
constexpr std::string_view kReasonFirmwareConfigQuery = "test.firmware-config-query";
/// The reason of a `GET` of the firmware settings with a body: answered `400`.
constexpr std::string_view kReasonFirmwareConfigBody = "test.firmware-config-body";
/// The reason of new firmware settings without the layout a kernel install needs (`CardConfigReady()`): answered `400`.
constexpr std::string_view kReasonFirmwareConfigNotReady = "test.firmware-config-not-ready";
/// The reason of firmware settings the card cannot open: answered `503`.
constexpr std::string_view kReasonFirmwareConfigUnreadable = "test.firmware-config-unreadable";
/// The reason of a request for a file of a card's first start with a query of another parameter than one `name`, and of a `GET` or a removal with a body: answered `400`.
constexpr std::string_view kReasonFirstStartFileQuery = "test.first-start-file-query";
/// The reason of a name that is none of the first start's files (`FindFirstStartFile()`): answered `400`.
constexpr std::string_view kReasonFirstStartFileName = "test.first-start-file-name";
/// The reason of a `GET` of a file of a card's first start that the card does not hold or cannot open: answered `404`.
constexpr std::string_view kReasonNoFirstStartFile = "test.no-first-start-file";
/// The reason of a hold of the card with a body, or with a query of another parameter than one `ms`: answered `400`.
constexpr std::string_view kReasonCardHoldQuery = "test.card-hold-query";
/// The reason of an `ms` that is not one to `kHoldDigitsMax` decimal digits of a number from `kCardHoldMsMin` to `kCardHoldMsMax`: answered `400`.
constexpr std::string_view kReasonCardHoldMs = "test.card-hold-ms";
/// The reason of a hold while an earlier one is not taken yet: answered `409`.
constexpr std::string_view kReasonCardHoldPending = "test.card-hold-pending";
/// The reason of a hold of the log file's writer with a body, or with a query of another parameter than one `ms`: answered `400`.
constexpr std::string_view kReasonLogHoldQuery = "test.log-hold-query";
/// The reason of an `ms` that is not one to `kHoldDigitsMax` decimal digits of a number from `kLogHoldMsMin` to `kLogHoldMsMax`: answered `400`.
constexpr std::string_view kReasonLogHoldMs = "test.log-hold-ms";
/// The reason of a hold of the log file's writer while an earlier one is not taken yet: answered `409`.
constexpr std::string_view kReasonLogHoldPending = "test.log-hold-pending";
/// The reason of a hold of the admin with a body, or with a query of another parameter than one `ms`: answered `400`.
constexpr std::string_view kReasonAdminHoldQuery = "test.admin-hold-query";
/// The reason of an `ms` that is not one to `kAdminHoldDigitsMax` decimal digits of a number from `kAdminHoldMsMin` to `kAdminHoldMsMax`: answered `400`.
constexpr std::string_view kReasonAdminHoldMs = "test.admin-hold-ms";
/// The reason of a restart that keeps the start counter, asked for with a query or a body, which it takes neither of: answered `400`.
constexpr std::string_view kReasonRestartKeepingStartsQuery = "test.restart-keeping-starts-query";

/** @brief What the query of a start asks for. */
struct PeriodAsked {
  std::uint32_t period_us = profiler::kPeriodDefaultUs;  ///< The time between two samples of a core, in microseconds; `profiler::kPeriodDefaultUs` by default, which an empty query asks for.
  std::string_view refusal{};                            ///< Why the query is refused with `400`: `kReasonProfileQuery` or `kReasonProfilePeriod`; empty by default, for a query the route takes.
};

/** @brief The numbers a value of a query may name, and how it may be written. */
struct NumberRange {
  std::size_t digits_max = 0;  ///< The most decimal digits the value may be written with: `kPeriodDigitsMax` for a `period_us`, `kHoldDigitsMax` or `kAdminHoldDigitsMax` for an `ms`; `0` by default, which no value meets.
  std::uint32_t least = 0;     ///< The smallest number it may name: `profiler::kPeriodMinUs` for a `period_us`, `kCardHoldMsMin`, `kLogHoldMsMin` or `kAdminHoldMsMin` for an `ms`; `0` by default.
  std::uint32_t most = 0;      ///< The largest number it may name: `profiler::kPeriodMaxUs` for a `period_us`, `kCardHoldMsMax`, `kLogHoldMsMax` or `kAdminHoldMsMax` for an `ms`; `0` by default.
};

/// What a `period_us` may be: up to `kPeriodDigitsMax` digits, from `profiler::kPeriodMinUs` to `profiler::kPeriodMaxUs`.
constexpr NumberRange kPeriodRange{.digits_max = kPeriodDigitsMax, .least = profiler::kPeriodMinUs, .most = profiler::kPeriodMaxUs};
/// What the `ms` of a hold of the card may be: up to `kHoldDigitsMax` digits, from `kCardHoldMsMin` to `kCardHoldMsMax`.
constexpr NumberRange kCardHoldRange{.digits_max = kHoldDigitsMax, .least = kCardHoldMsMin, .most = kCardHoldMsMax};
/// What the `ms` of a hold of the log file's writer may be: up to `kHoldDigitsMax` digits, from `kLogHoldMsMin` to `kLogHoldMsMax`.
constexpr NumberRange kLogHoldRange{.digits_max = kHoldDigitsMax, .least = kLogHoldMsMin, .most = kLogHoldMsMax};
/// What the `ms` of a hold of the admin may be: up to `kAdminHoldDigitsMax` digits, from `kAdminHoldMsMin` to `kAdminHoldMsMax`.
constexpr NumberRange kAdminHoldRange{.digits_max = kAdminHoldDigitsMax, .least = kAdminHoldMsMin, .most = kAdminHoldMsMax};

/** @brief What a hold's route takes, and the reasons it refuses the rest with. */
struct HoldRule {
  NumberRange range{};              ///< What the `ms` may be: `kCardHoldRange`, `kLogHoldRange` or `kAdminHoldRange`; by default a range no value meets.
  std::string_view reason_query{};  ///< The reason for a body, or a query of another parameter than one `ms`: `kReasonCardHoldQuery`, `kReasonLogHoldQuery` or `kReasonAdminHoldQuery`; empty by default.
  std::string_view reason_ms{};     ///< The reason for an `ms` outside `range`: `kReasonCardHoldMs`, `kReasonLogHoldMs` or `kReasonAdminHoldMs`; empty by default.
};

/// What a hold of the card takes: an `ms` in `kCardHoldRange`, with the card hold's reasons.
constexpr HoldRule kCardHoldRule{.range = kCardHoldRange, .reason_query = kReasonCardHoldQuery, .reason_ms = kReasonCardHoldMs};
/// What a hold of the log file's writer takes: an `ms` in `kLogHoldRange`, with the log hold's reasons.
constexpr HoldRule kLogHoldRule{.range = kLogHoldRange, .reason_query = kReasonLogHoldQuery, .reason_ms = kReasonLogHoldMs};
/// What a hold of the admin takes: an `ms` in `kAdminHoldRange`, with the admin hold's reasons.
constexpr HoldRule kAdminHoldRule{.range = kAdminHoldRange, .reason_query = kReasonAdminHoldQuery, .reason_ms = kReasonAdminHoldMs};

/**
 * @brief The number a value of a query names, in a range.
 * @param value The value, as it is written in the query.
 * @param range What it may be: `kPeriodRange` for a `period_us`, `kCardHoldRange`, `kLogHoldRange` or `kAdminHoldRange` for an `ms`.
 * @return The number; `std::nullopt` unless @p value is one to `range.digits_max` decimal digits and nothing else, of a number from `range.least` to `range.most`.
 */
std::optional<std::uint32_t> NumberOf(std::string_view value, const NumberRange &range) {
  if (value.size() > range.digits_max) {
    return std::nullopt;
  }
  const std::optional<std::uint32_t> number = WholeNumber<std::uint32_t>(value);
  if (!number || *number < range.least || *number > range.most) {
    return std::nullopt;
  }
  return number;
}

/**
 * @brief The value of a query that is to hold one parameter alone.
 * @param query The request's query; empty for none.
 * @param key The parameter's key.
 * @return Its value as it is written; `std::nullopt` for an empty query, one with a second parameter, and one of another key.
 */
std::optional<std::string_view> OnlyValue(std::string_view query, std::string_view key) {
  return query.find(kParameterSeparator) == std::string_view::npos ? http::QueryValue(query, key) : std::nullopt;
}

/**
 * @brief The length of a hold a request asks for, or the refusal of the request.
 * @param request The request, whose query is one `ms` and which has no body.
 * @param answer Where the refusal goes where the request is none to take: `400` with the rule's `reason_query` for a body or a query of another parameter than one `ms`, `400` with its `reason_ms` for an `ms` outside its `range`.
 * @param rule What the hold takes: `kCardHoldRule`, `kLogHoldRule` or `kAdminHoldRule`.
 * @return The milliseconds; `std::nullopt` once the request is refused.
 */
std::optional<std::uint32_t> HoldMsAsked(const Request &request, Answer &answer, const HoldRule &rule) {
  const std::optional<std::string_view> value = OnlyValue(request.head->query, kKeyMs);
  if (!request.body.empty() || !value) {
    answer.Refuse(http::kStatusBadRequest, rule.reason_query);
    return std::nullopt;
  }
  const std::optional<std::uint32_t> ms = NumberOf(*value, rule.range);
  if (!ms) {
    answer.Refuse(http::kStatusBadRequest, rule.reason_ms);
  }
  return ms;
}

/**
 * @brief Reads the query of a start.
 * @param query The request's query; empty for none.
 * @return The period it asks for, or why it is refused: any parameter but one `period_us`, a second `period_us` among them, with `kReasonProfileQuery`, and a `period_us` that is no period with `kReasonProfilePeriod`.
 */
PeriodAsked PeriodAskedBy(std::string_view query) {
  if (query.empty()) {
    return {};
  }
  const std::optional<std::string_view> value = OnlyValue(query, kKeyPeriodUs);
  if (!value) {
    return {.refusal = kReasonProfileQuery};
  }
  const std::optional<std::uint32_t> period = NumberOf(*value, kPeriodRange);
  if (!period) {
    return {.refusal = kReasonProfilePeriod};
  }
  return {.period_us = *period};
}

/**
 * @brief Refuses a request that has a body where its route takes none.
 * @param request The request.
 * @param answer Where the refusal goes: `400` with @p reason.
 * @param reason The route's reason for it: `kReasonProfileBody` for the profile's routes, `kReasonFirmwareConfigBody` for reading the firmware settings, `kReasonRestartKeepingStartsQuery` for a restart that keeps the start counter.
 * @return `true` if the request has a body and is refused.
 */
bool RefusedForBody(const Request &request, Answer &answer, std::string_view reason) {
  if (request.body.empty()) {
    return false;
  }
  answer.Refuse(http::kStatusBadRequest, reason);
  return true;
}

/**
 * @brief Refuses a request that has a query where its route takes none.
 * @param request The request.
 * @param answer Where the refusal goes: `400` with @p reason.
 * @param reason The route's reason for it: `kReasonProfileQuery` for a stop or a download of a profile, `kReasonFirmwareConfigQuery` for the firmware settings, `kReasonRestartKeepingStartsQuery` for a restart that keeps the start counter.
 * @return `true` if the request has a query and is refused.
 */
bool RefusedForQuery(const Request &request, Answer &answer, std::string_view reason) {
  if (request.head->query.empty()) {
    return false;
  }
  answer.Refuse(http::kStatusBadRequest, reason);
  return true;
}

/**
 * @brief The name a removal asks for: the query's one `name`, decoded as a form writes it (`http::FormDecoded()`).
 * @param request The request.
 * @return The decoded name; `std::nullopt` for a request with a body, or with a query of another parameter than one `name`.
 */
std::optional<std::string> NameAsked(const Request &request) {
  const std::optional<std::string_view> value = OnlyValue(request.head->query, kKeyName);
  if (!request.body.empty() || !value) {
    return std::nullopt;
  }
  return http::FormDecoded(*value);
}

/**
 * @brief Whether a name names a file in one folder, the Discs folder or the folder of copies, and nothing outside it.
 * @param name The name, decoded from the query.
 * @return `true` unless it is empty, holds one of `kPathSeparators`, or holds `kParentStep`.
 */
bool IsFileName(std::string_view name) {
  return !name.empty() && name.find_first_of(kPathSeparators) == std::string_view::npos && name.find(kParentStep) == std::string_view::npos;
}

/**
 * @brief Writes what a stop answers.
 * @param stopped The stopped recording's figures.
 * @param body Where they go: `period_us`, `seconds_held` with `kSecondsHeldPlaces` places, `bytes`, and `cores` with one object of `bytes_written` and `records_overwritten` for each core the machine has.
 */
void WriteStopped(const ProfileStopped &stopped, json::Writer &body) {
  const std::span<const ProfileCore> cores = std::span(stopped.cores).first(std::min(stopped.core_count, stopped.cores.size()));
  body.BeginObject();
  body.Key(kKeyPeriodUs);
  body.Integer(stopped.period_us);
  body.Key(kKeySecondsHeld);
  body.Decimal(stopped.seconds_held, kSecondsHeldPlaces);
  body.Key(kKeyBytes);
  body.Integer(static_cast<std::int64_t>(stopped.bytes));
  body.Key(kKeyCores);
  body.BeginArray();
  for (const ProfileCore &core : cores) {
    body.BeginObject();
    body.Key(kKeyBytesWritten);
    body.Integer(static_cast<std::int64_t>(core.bytes_written));
    body.Key(kKeyRecordsOverwritten);
    body.Integer(static_cast<std::int64_t>(core.records_overwritten));
    body.EndObject();
  }
  body.EndArray();
  body.EndObject();
}

}  // namespace

RouteAccess TestRoutes::AccessOf(http::Method method, std::string_view path) const {
  if (method == http::Method::kGet && path == kPathClaimCode) {
    return RouteAccess::kPublic;
  }
  const bool is_get = method == http::Method::kGet && (path == kPathScreen || path == kPathLog || path == kPathProfile || path == kPathFirmwareConfig || path == kPathSystemDigest || path == kPathFirstStartFile);
  const bool is_post = method == http::Method::kPost && (path == kPathKey || path == kPathMouse || path == kPathCard || path == kPathRemoveWifi || path == kPathRemovePassword || path == kPathRemoveDisc || path == kPathRemoveSystem || path == kPathRemoveBackup || path == kPathMakeDisk ||
                                                         path == kPathProfileStart || path == kPathProfileStop || path == kPathFirmwareConfig || path == kPathCardHold || path == kPathLogHold || path == kPathAdminHold ||
                                                         path == kPathRestartKeepingStarts || path == kPathFirstStartFile || path == kPathRemoveFirstStartFile);
  return is_get || is_post ? RouteAccess::kSession : RouteAccess::kNone;
}

void TestRoutes::Respond(const TestApiReply &reply, Answer &answer) {
  if (reply.status == kTestReplyOk) {
    answer.Succeed();
  } else {
    answer.Refuse(reply.status, reply.Reason());
  }
}

void TestRoutes::ShowScreen(std::string_view query, Answer &answer) {
  const bool cube = !query.empty();
  if (cube && OnlyValue(query, kKeySlot) != kCubeSlot) {
    answer.Refuse(http::kStatusBadRequest, kReasonScreenQuery);
    return;
  }
  const TestApiScreenshot screenshot = cube ? m_pMachine->CubeScreen() : m_pMachine->Screen();
  if (screenshot.reply.status != kTestReplyOk) {
    Respond(screenshot.reply, answer);
    return;
  }
  BodyLeases<HeldBytesBody, kTestScreensLent>::Lease *lease = m_Screens.Take();
  if (lease == nullptr) {
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  // The capture's buffer is the machine's one, which the next picture taken writes over, so the answer sends a copy of its own.
  if (!lease->Held().Assign(screenshot.ppm)) {
    lease->Release();
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  answer.SetSource(*lease, kTypeScreen);
}

void TestRoutes::ShowLog(Answer &answer) {
  const OpenedBody log = m_pMachine->OpenLog();
  switch (log.outcome) {
    case BodyOpen::kOpened:
      answer.SetSource(*log.body, kTypeText);
      break;
    case BodyOpen::kAbsent:
      answer.Refuse(http::kStatusUnavailable, kReasonLogUnreadable);
      break;
    case BodyOpen::kBusy:
      answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
      break;
  }
}

void TestRoutes::ShowClaimCode(Answer &answer) {
  const std::optional<std::string_view> code = m_pMachine->ClaimCode();
  if (!code) {
    answer.Refuse(http::kStatusNotFound, kReasonNoClaimCode);
    return;
  }
  json::Writer &body = answer.Body();
  body.BeginObject();
  body.Key(kKeyCode);
  body.String(*code);
  body.EndObject();
}

void TestRoutes::StartProfile(const Request &request, Answer &answer) {
  if (RefusedForBody(request, answer, kReasonProfileBody)) {
    return;
  }
  const PeriodAsked asked = PeriodAskedBy(request.head->query);
  if (!asked.refusal.empty()) {
    answer.Refuse(http::kStatusBadRequest, asked.refusal);
    return;
  }
  // A download reads the records where they lie, and a start writes over them.
  if (m_Profiles.LentCount() > 0) {
    answer.Refuse(http::kStatusConflict, kReasonProfileDownloading);
    return;
  }
  switch (m_pMachine->StartProfile(asked.period_us)) {
    case ProfileStart::kStarted:
      answer.Succeed();
      break;
    case ProfileStart::kRecording:
      answer.Refuse(http::kStatusConflict, kReasonProfileRecording);
      break;
    case ProfileStart::kBadPeriod:
      answer.Refuse(http::kStatusBadRequest, kReasonProfilePeriod);
      break;
    case ProfileStart::kNoMemory:
      answer.Refuse(http::kStatusUnavailable, kReasonProfileNoMemory);
      break;
    case ProfileStart::kCoreSilent:
      answer.Refuse(http::kStatusUnavailable, kReasonProfileCoreSilent);
      break;
  }
}

void TestRoutes::StopProfile(const Request &request, Answer &answer) {
  if (RefusedForBody(request, answer, kReasonProfileBody) || RefusedForQuery(request, answer, kReasonProfileQuery)) {
    return;
  }
  const ProfileStopped stopped = m_pMachine->StopProfile();
  switch (stopped.outcome) {
    case ProfileStop::kStopped:
      WriteStopped(stopped, answer.Body());
      break;
    case ProfileStop::kNotRecording:
      answer.Refuse(http::kStatusConflict, kReasonProfileNotRecording);
      break;
    case ProfileStop::kCoreSilent:
      answer.Refuse(http::kStatusUnavailable, kReasonProfileCoreSilent);
      break;
  }
}

void TestRoutes::ShowProfile(const Request &request, Answer &answer) {
  if (RefusedForBody(request, answer, kReasonProfileBody) || RefusedForQuery(request, answer, kReasonProfileQuery)) {
    return;
  }
  BodyLeases<profiler::RecordingBytes, kTestProfilesLent>::Lease *lease = m_Profiles.Take();
  if (lease == nullptr) {
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  switch (m_pMachine->OpenProfile(lease->Held())) {
    case ProfileOpen::kOpened:
      answer.SetSource(*lease, kTypeProfile);
      break;
    case ProfileOpen::kRecording:
      lease->Release();
      answer.Refuse(http::kStatusConflict, kReasonProfileRecording);
      break;
    case ProfileOpen::kNone:
      lease->Release();
      answer.Refuse(http::kStatusNotFound, kReasonNoProfile);
      break;
  }
}

void TestRoutes::ShowFirmwareConfig(const Request &request, Answer &answer) {
  if (RefusedForQuery(request, answer, kReasonFirmwareConfigQuery) || RefusedForBody(request, answer, kReasonFirmwareConfigBody)) {
    return;
  }
  const OpenedBody config = m_pMachine->OpenFirmwareConfig();
  switch (config.outcome) {
    case BodyOpen::kOpened:
      answer.SetSource(*config.body, kTypeText);
      break;
    case BodyOpen::kAbsent:
      answer.Refuse(http::kStatusUnavailable, kReasonFirmwareConfigUnreadable);
      break;
    case BodyOpen::kBusy:
      answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
      break;
  }
}

void TestRoutes::ReplaceFirmwareConfig(const Request &request, Answer &answer) {
  if (RefusedForQuery(request, answer, kReasonFirmwareConfigQuery)) {
    return;
  }
  if (request.body.size() > kConfigBytesMax) {
    answer.Refuse(http::kStatusContentTooLarge, kReasonTooLarge);
    return;
  }
  // The admin installs a kernel only on a card whose `config.txt` has this layout, so a file without it is never written.
  if (!CardConfigReady(request.body)) {
    answer.Refuse(http::kStatusBadRequest, kReasonFirmwareConfigNotReady);
    return;
  }
  Respond(m_pMachine->ReplaceFirmwareConfig(request.body), answer);
}

std::optional<FirstStartFile> TestRoutes::FirstStartFileAsked(const Request &request, bool takes_body, Answer &answer) {
  const std::optional<std::string_view> value = OnlyValue(request.head->query, kKeyName);
  if (!value || (!takes_body && !request.body.empty())) {
    answer.Refuse(http::kStatusBadRequest, kReasonFirstStartFileQuery);
    return std::nullopt;
  }
  // The name is looked up decoded and whole, so it names one of the four files and no path to another.
  const std::optional<FirstStartFile> file = FindFirstStartFile(http::FormDecoded(*value));
  if (!file) {
    answer.Refuse(http::kStatusBadRequest, kReasonFirstStartFileName);
  }
  return file;
}

void TestRoutes::ShowFirstStartFile(const Request &request, Answer &answer) {
  const std::optional<FirstStartFile> file = FirstStartFileAsked(request, false, answer);
  if (!file) {
    return;
  }
  const OpenedBody opened = m_pMachine->OpenFirstStartFile(*file);
  switch (opened.outcome) {
    case BodyOpen::kOpened:
      answer.SetSource(*opened.body, kTypeText);
      break;
    case BodyOpen::kAbsent:
      answer.Refuse(http::kStatusNotFound, kReasonNoFirstStartFile);
      break;
    case BodyOpen::kBusy:
      answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
      break;
  }
}

void TestRoutes::ReplaceFirstStartFile(const Request &request, Answer &answer) {
  const std::optional<FirstStartFile> file = FirstStartFileAsked(request, true, answer);
  if (!file) {
    return;
  }
  if (request.body.size() > kFirstStartFileBytesMax) {
    answer.Refuse(http::kStatusContentTooLarge, kReasonTooLarge);
    return;
  }
  Respond(m_pMachine->ReplaceFirstStartFile(*file, request.body), answer);
}

void TestRoutes::RemoveFirstStartFile(const Request &request, Answer &answer) {
  const std::optional<FirstStartFile> file = FirstStartFileAsked(request, false, answer);
  if (!file) {
    return;
  }
  Respond(m_pMachine->RemoveFirstStartFile(*file), answer);
}

void TestRoutes::RemovePassword(const Request &request, Answer &answer) {
  if (RefusedForBody(request, answer, kReasonRemovePasswordInput) || RefusedForQuery(request, answer, kReasonRemovePasswordInput)) {
    return;
  }
  Respond(m_pMachine->RemovePassword(), answer);
}

void TestRoutes::RemoveDisc(const Request &request, Answer &answer) {
  const std::optional<std::string> name = NameAsked(request);
  if (!name) {
    answer.Refuse(http::kStatusBadRequest, kReasonRemoveDiscQuery);
    return;
  }
  // The separators are looked for in the decoded name, so `%2F` is one as much as `/`.
  if (!IsFileName(*name)) {
    answer.Refuse(http::kStatusBadRequest, kReasonRemoveDiscName);
    return;
  }
  switch (m_pMachine->RemoveDisc(*name)) {
    case DiscRemoval::kRemoved:
      answer.Succeed();
      break;
    case DiscRemoval::kAbsent:
      answer.Refuse(http::kStatusNotFound, kReasonNoDisc);
      break;
    case DiscRemoval::kFailed:
      answer.Refuse(http::kStatusUnavailable, kReasonDiscNotRemoved);
      break;
  }
}

void TestRoutes::RemoveSystem(const Request &request, Answer &answer) {
  const std::optional<std::string> name = NameAsked(request);
  if (!name) {
    answer.Refuse(http::kStatusBadRequest, kReasonRemoveSystemQuery);
    return;
  }
  const KnownSystem *system = FindSystem(*name);
  if (system == nullptr) {
    answer.Refuse(http::kStatusBadRequest, kReasonRemoveSystemName);
    return;
  }
  switch (m_pMachine->RemoveSystem(*system)) {
    case DiskFileRemoval::kRemoved:
      answer.Succeed();
      break;
    case DiskFileRemoval::kAbsent:
      answer.Refuse(http::kStatusNotFound, kReasonNoSystem);
      break;
    case DiskFileRemoval::kInADrive:
      answer.Refuse(http::kStatusConflict, kReasonSystemInADrive);
      break;
    case DiskFileRemoval::kFailed:
      answer.Refuse(http::kStatusUnavailable, kReasonSystemNotRemoved);
      break;
  }
}

void TestRoutes::DigestSystem(const Request &request, Answer &answer) {
  const std::string_view query = request.head->query;
  const std::optional<std::string_view> name_value = http::QueryValue(query, kKeyName);
  const std::optional<std::string_view> from_value = http::QueryValue(query, kKeyFrom);
  // The query holds exactly the two parameters, so one separator stands between them.
  const bool two_parameters = std::ranges::count(query, kParameterSeparator) == 1;
  const std::optional<std::uint64_t> from = from_value ? WholeNumber<std::uint64_t>(*from_value) : std::nullopt;
  if (!request.body.empty() || !two_parameters || !name_value || !from) {
    answer.Refuse(http::kStatusBadRequest, kReasonSystemDigestQuery);
    return;
  }
  const KnownSystem *system = FindSystem(http::FormDecoded(*name_value));
  if (system == nullptr) {
    answer.Refuse(http::kStatusBadRequest, kReasonSystemDigestName);
    return;
  }
  const SystemDigest digest = m_pMachine->DigestSystem(*system, *from);
  switch (digest.outcome) {
    case DigestOutcome::kRead:
    case DigestOutcome::kReading:
      break;
    case DigestOutcome::kAbsent:
      answer.Refuse(http::kStatusNotFound, kReasonNoSystem);
      return;
    case DigestOutcome::kElsewhere:
      answer.Refuse(http::kStatusConflict, kReasonSystemDigestFrom);
      return;
    case DigestOutcome::kFailed:
      answer.Refuse(http::kStatusUnavailable, kReasonSystemUnreadable);
      return;
  }
  json::Writer &body = answer.Body();
  body.BeginObject();
  body.Key(kKeyRead);
  body.Integer(static_cast<std::int64_t>(digest.read));
  body.Key(kKeyOf);
  body.Integer(static_cast<std::int64_t>(digest.of));
  if (digest.outcome == DigestOutcome::kRead) {
    std::array<char, crypto::kSha1Bytes * kHexDigitsPerByte> digits{};
    static_cast<void>(WriteHex(digest.digest, digits));  // the digits are sized for the digest, so it fits
    body.Key(kKeySha1);
    body.String(std::string_view(digits.data(), digits.size()));
  }
  body.EndObject();
}

void TestRoutes::RemoveBackup(const Request &request, Answer &answer) {
  const std::optional<std::string> name = NameAsked(request);
  if (!name) {
    answer.Refuse(http::kStatusBadRequest, kReasonRemoveBackupQuery);
    return;
  }
  // As for a disc, the separators are looked for in the decoded name.
  if (!IsFileName(*name)) {
    answer.Refuse(http::kStatusBadRequest, kReasonRemoveBackupName);
    return;
  }
  switch (m_pMachine->RemoveBackup(*name)) {
    case DiskFileRemoval::kRemoved:
      answer.Succeed();
      break;
    case DiskFileRemoval::kAbsent:
      answer.Refuse(http::kStatusNotFound, kReasonNoBackup);
      break;
    case DiskFileRemoval::kInADrive:
      answer.Refuse(http::kStatusConflict, kReasonBackupInADrive);
      break;
    case DiskFileRemoval::kFailed:
      answer.Refuse(http::kStatusUnavailable, kReasonBackupNotRemoved);
      break;
  }
}

void TestRoutes::MakeDisk(const Request &request, Answer &answer) {
  const std::optional<std::string> name = NameAsked(request);
  if (!name) {
    answer.Refuse(http::kStatusBadRequest, kReasonMakeDiskQuery);
    return;
  }
  const KnownSystem *system = FindSystem(*name);
  if (system == nullptr) {
    answer.Refuse(http::kStatusBadRequest, kReasonMakeDiskName);
    return;
  }
  switch (m_pMachine->MakeDisk(*system)) {
    case TestDiskMaking::kMade:
      answer.Succeed();
      break;
    case TestDiskMaking::kPresent:
      answer.Refuse(http::kStatusConflict, kReasonDiskPresent);
      break;
    case TestDiskMaking::kFailed:
      answer.Refuse(http::kStatusUnavailable, kReasonDiskNotMade);
      break;
  }
}

void TestRoutes::HoldCard(const Request &request, Answer &answer) {
  const std::optional<std::uint32_t> ms = HoldMsAsked(request, answer, kCardHoldRule);
  if (!ms) {
    return;
  }
  if (!m_pMachine->HoldCard(*ms)) {
    answer.Refuse(http::kStatusConflict, kReasonCardHoldPending);
    return;
  }
  answer.Succeed();
}

void TestRoutes::HoldLog(const Request &request, Answer &answer) {
  const std::optional<std::uint32_t> ms = HoldMsAsked(request, answer, kLogHoldRule);
  if (!ms) {
    return;
  }
  if (!m_pMachine->HoldLog(*ms)) {
    answer.Refuse(http::kStatusConflict, kReasonLogHoldPending);
    return;
  }
  answer.Succeed();
}

void TestRoutes::HoldAdmin(const Request &request, Answer &answer) {
  const std::optional<std::uint32_t> ms = HoldMsAsked(request, answer, kAdminHoldRule);
  if (!ms) {
    return;
  }
  m_pMachine->HoldAdmin(*ms);
  answer.Succeed();
}

void TestRoutes::RestartKeepingStarts(const Request &request, Answer &answer) {
  if (RefusedForQuery(request, answer, kReasonRestartKeepingStartsQuery) || RefusedForBody(request, answer, kReasonRestartKeepingStartsQuery)) {
    return;
  }
  const unsigned starts = m_pMachine->KeepStartsAtNextRestart();
  json::Writer &body = answer.Body();
  body.BeginObject();
  body.Key(kKeyStarts);
  body.Integer(starts);
  body.EndObject();
  // As `POST /api/reboot` does, the NeXT is asked to switch itself off first, so NeXTSTEP leaves its disk clean.
  answer.RequestPower(PowerAction::kRestart);
}

void TestRoutes::Handle(const Request &request, Answer &answer) {
  const std::string_view path = request.head->path;
  const std::string_view query = request.head->query;
  if (path == kPathClaimCode) {
    ShowClaimCode(answer);
  } else if (path == kPathScreen) {
    ShowScreen(query, answer);
  } else if (path == kPathKey) {
    Respond(m_pMachine->Key(query), answer);
  } else if (path == kPathMouse) {
    Respond(m_pMachine->Mouse(query), answer);
  } else if (path == kPathCard) {
    Respond(m_pMachine->Card(query), answer);
  } else if (path == kPathRemoveWifi) {
    Respond(m_pMachine->RemoveWifi(), answer);
  } else if (path == kPathRemovePassword) {
    RemovePassword(request, answer);
  } else if (path == kPathRemoveDisc) {
    RemoveDisc(request, answer);
  } else if (path == kPathRemoveSystem) {
    RemoveSystem(request, answer);
  } else if (path == kPathSystemDigest) {
    DigestSystem(request, answer);
  } else if (path == kPathRemoveBackup) {
    RemoveBackup(request, answer);
  } else if (path == kPathMakeDisk) {
    MakeDisk(request, answer);
  } else if (path == kPathProfileStart) {
    StartProfile(request, answer);
  } else if (path == kPathProfileStop) {
    StopProfile(request, answer);
  } else if (path == kPathProfile) {
    ShowProfile(request, answer);
  } else if (path == kPathFirmwareConfig && request.head->method == http::Method::kPost) {
    ReplaceFirmwareConfig(request, answer);
  } else if (path == kPathFirmwareConfig) {
    ShowFirmwareConfig(request, answer);
  } else if (path == kPathFirstStartFile && request.head->method == http::Method::kPost) {
    ReplaceFirstStartFile(request, answer);
  } else if (path == kPathFirstStartFile) {
    ShowFirstStartFile(request, answer);
  } else if (path == kPathRemoveFirstStartFile) {
    RemoveFirstStartFile(request, answer);
  } else if (path == kPathCardHold) {
    HoldCard(request, answer);
  } else if (path == kPathLogHold) {
    HoldLog(request, answer);
  } else if (path == kPathAdminHold) {
    HoldAdmin(request, answer);
  } else if (path == kPathRestartKeepingStarts) {
    RestartKeepingStarts(request, answer);
  } else {
    ShowLog(answer);
  }
}

}  // namespace prvsly::admin
