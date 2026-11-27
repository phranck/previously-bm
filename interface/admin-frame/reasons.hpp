/**
 * @file reasons.hpp
 * @brief The names the admin gives what happened, so the page can say it in words.
 *
 * An answer that refuses something carries one of these as its `reason`. They
 * do not change with the language the page is read in; the page turns each into
 * a sentence from its catalog. A reason has the form `topic.what-happened`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_REASONS_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_REASONS_HPP_

#include <string_view>

namespace prvsly::admin {

/// The request is addressed to a name that is none of this machine's: answered `421`.
inline constexpr std::string_view kReasonAnotherHost = "request.another-host";

/// A POST does not say it comes from this machine's own page: answered `403`.
inline constexpr std::string_view kReasonAnotherOrigin = "request.another-origin";

/// The request's body is larger than the admin takes: answered `413`, and the connection ends.
inline constexpr std::string_view kReasonTooLarge = "request.too-large";

/// The request, or its body, cannot be read as the route needs: answered `400` or, for a head, `400`, `414`, `431`, `501` or `505`.
inline constexpr std::string_view kReasonUnreadable = "request.unreadable";

/// There is no such route: answered `404`.
inline constexpr std::string_view kReasonNotFound = "request.not-found";

/// The request changes something and the browser has not signed in: answered `403`.
inline constexpr std::string_view kReasonPasswordRequired = "password.required";

/// The password given is wrong, or the machine has none: answered `403`, alike for both.
inline constexpr std::string_view kReasonPasswordRefused = "password.refused";

/// A claim of a machine without a password that does not bring the code its screen shows (`ClaimCode`): answered `403`; it counts as a wrong password.
inline constexpr std::string_view kReasonClaimCodeRefused = "claim.code-refused";

/// A restart or power-off refused because the kernel the machine would start next is not there or not the one installed (`StartCheck`): answered `409`.
inline constexpr std::string_view kReasonKernelNotStartable = "kernel.not-startable";

/// The source got the password wrong too often lately: answered `429`.
inline constexpr std::string_view kReasonTooManyAttempts = "password.too-many-attempts";

/// What was given cannot be a password: answered `400`.
inline constexpr std::string_view kReasonNotAcceptable = "password.not-acceptable";

/// The machine has nothing to keep a password with: answered `503`.
inline constexpr std::string_view kReasonNowhereToKeep = "password.nowhere-to-keep-it";

/// The password could not be written: answered `503`.
inline constexpr std::string_view kReasonCannotBeKept = "password.cannot-be-kept";

/// The file that holds the password exists and cannot be read, so the machine is locked: answered `503`.
inline constexpr std::string_view kReasonPasswordUnreadable = "password.unreadable";

/// The source of randomness does not work, so no session or salt can be made: answered `503`.
inline constexpr std::string_view kReasonNoRandomness = "password.no-randomness";

/// The source holds as many streams of a route as it may, or the route as many as it keeps open (the `StreamLimits` of its `StreamCount`, `kStreamsPerSource` and `kStreamsInAll` for Activity Monitor's): answered `503`.
inline constexpr std::string_view kReasonTooManyStreams = "stream.too-many";

/// Every body the admin keeps for answers of this kind is still being sent to another browser, so this request gets none rather than one of theirs (`BodyLeases`), or another kernel is still on its way to the card, and the admin takes one at a time (`KernelRoutes`): answered `503`.
inline constexpr std::string_view kReasonBodiesBusy = "server.busy";

/// The admin failed to make its own answer: answered `500`, and the connection ends.
inline constexpr std::string_view kReasonServerError = "server.error";

/// The file of saved configurations is there and cannot be read, so nothing in it is changed: answered `409`.
inline constexpr std::string_view kReasonSavedNotReadable = "saved.not-readable";

/// No saved configuration has the name a request gave: answered `409`.
inline constexpr std::string_view kReasonSavedNoSuch = "saved.no-such";

/// A configuration was saved under its name: answered `200`.
inline constexpr std::string_view kReasonSavedKept = "saved.kept";

/// A saved configuration has another name now: answered `200`.
inline constexpr std::string_view kReasonSavedRenamed = "saved.renamed";

/// A saved configuration was taken away: answered `200`.
inline constexpr std::string_view kReasonSavedRemoved = "saved.removed";

/// A configuration was given no name, or only blanks: answered `409`.
inline constexpr std::string_view kReasonSavedNameNeeded = "saved.name-needed";

/// A configuration's name is longer than the File Viewer shows: answered `409`.
inline constexpr std::string_view kReasonSavedNameTooLong = "saved.name-too-long";

/// A configuration's name holds a `/`, which reads as a folder: answered `409`.
inline constexpr std::string_view kReasonSavedNameHasASeparator = "saved.name-has-a-separator";

/// A configuration's name holds a control character: answered `409`.
inline constexpr std::string_view kReasonSavedNameHasAControlCharacter = "saved.name-has-a-control-character";

/// A configuration's name is one of the catalogue's, or another saved one's, in any case: answered `409`.
inline constexpr std::string_view kReasonSavedNameTaken = "saved.name-taken";

/// The file of saved configurations could not be written, or would be larger than the admin keeps: answered `409`.
inline constexpr std::string_view kReasonSavedCouldNotWrite = "saved.could-not-write";

/// No machine of the catalogue and no saved configuration has the identifier a request gave: answered `409`.
inline constexpr std::string_view kReasonMachineNoSuch = "machine.no-such";

/// `previous.cfg` holds the machine asked for already, so nothing in it changed: answered `200`.
inline constexpr std::string_view kReasonMachineWasAlreadySet = "machine.was-already-set";

/// `previous.cfg` holds the machine asked for now, and the emulator runs it from its next start: answered `200`.
inline constexpr std::string_view kReasonMachineSetForNextStart = "machine.set-for-next-start";

/// `previous.cfg` could not be read or written, so it is as it was: answered `409`.
inline constexpr std::string_view kReasonFileNotReadable = "file.not-readable";

/// The `detail` of an answer about a file the admin keeps that could not be read: `"cannot read"`, as the Python admin's begins. The saved configurations (`ConfigurationRoutes`) and the software catalog (`SoftwareRoutes`) answer it.
inline constexpr std::string_view kDetailCannotRead = "cannot read";

/// The `detail` of an answer about a file the admin keeps that could not be written: `"cannot write"`, as the Python admin's begins. Answered by the same routes as `kDetailCannotRead`.
inline constexpr std::string_view kDetailCannotWrite = "cannot write";

/**
 * The machine has nowhere to look for a newer build, so no release is known and none can be installed: answered `200` by `GET /api/update` and `GET /api/updates` (`MachineRoutes`), beside the members the page reads, so the page says it once instead of asking again.
 *
 * P063 (the HTTPS client, which reads the releases on GitHub) replaces this answer with the release it finds.
 */
inline constexpr std::string_view kReasonUpdateNoSource = "update.no-source";

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_REASONS_HPP_
