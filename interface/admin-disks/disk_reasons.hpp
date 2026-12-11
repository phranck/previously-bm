/**
 * @file disk_reasons.hpp
 * @brief The names the disk routes give what happened, which the page's catalogs say in words as `told.<reason>`.
 *
 * Each is a reason of the Python admin's (`admin/interface/answers.d.ts`), so
 * the interface's sentences, `.one` and `.other` forms included, fit the
 * kernel's answers unchanged. The frame's own reasons are in
 * `interface/admin-frame/reasons.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_DISKS_DISK_REASONS_HPP_
#define PRVSLY_INTERFACE_ADMIN_DISKS_DISK_REASONS_HPP_

#include <string_view>

namespace prvsly::admin {

/// No system has the identifier the request sent: `disk.no-such`, with the identifier as `asked`. Answered `409`.
inline constexpr std::string_view kReasonDiskNoSuch = "disk.no-such";
/// The system's disk is not on the card: `disk.not-here`, with its `name`. Answered `409`.
inline constexpr std::string_view kReasonDiskNotHere = "disk.not-here";
/// The machine boots the disk, as the Control Board's Disks panel sets it: `disk.booting`, with the system's name as `machine` and the settings changed as `lines`.
inline constexpr std::string_view kReasonDiskBooting = "disk.booting";
/// The machine booted that disk already: `disk.was-already-set`, with `machine`.
inline constexpr std::string_view kReasonDiskWasAlreadySet = "disk.was-already-set";
/// No disc of that name is in the folder of discs: `disc.no-such`. Answered `409`.
inline constexpr std::string_view kReasonDiscNoSuch = "disc.no-such";
/// Every drive but the first holds a disk: `disc.no-free-slot`. Answered `409`.
inline constexpr std::string_view kReasonDiscNoFreeSlot = "disc.no-free-slot";
/// The drive asked for is none of the seven: `disc.no-such-slot`. Answered `409`.
inline constexpr std::string_view kReasonDiscNoSuchSlot = "disc.no-such-slot";
/// The drive asked for holds the disk the machine boots: `disc.that-is-the-disk`. Answered `409`.
inline constexpr std::string_view kReasonDiscThatIsTheDisk = "disc.that-is-the-disk";
/// The drive asked for holds nothing: `disc.nothing-there`. Answered `409`.
inline constexpr std::string_view kReasonDiscNothingThere = "disc.nothing-there";
/// The disc is in a drive, as the Control Board's Disks panel puts it in: `disc.inserted`, with its name as `machine` and the settings changed as `lines`.
inline constexpr std::string_view kReasonDiscInserted = "disc.inserted";
/// The drive held that disc already: `disc.was-already-in`, with `machine`.
inline constexpr std::string_view kReasonDiscWasAlreadyIn = "disc.was-already-in";
/// The disc is out, as the Control Board's Disks panel takes it out: `disc.ejected`, with its name as `machine` and the settings changed as `lines`.
inline constexpr std::string_view kReasonDiscEjected = "disc.ejected";
/// The drive held nothing already: `disc.was-already-out`, with `machine`.
inline constexpr std::string_view kReasonDiscWasAlreadyOut = "disc.was-already-out";
/// A copy or a fetch is under way: `setup.asked`, with the job as `job`.
inline constexpr std::string_view kReasonSetupAsked = "setup.asked";
/// `POST /api/setup` named a job the admin does not take: `setup.no-such-job`. Answered `409`.
inline constexpr std::string_view kReasonNoSuchJob = "setup.no-such-job";
/// The request named a system there is none of: `setup.no-such-system`. Answered `409`.
inline constexpr std::string_view kReasonNoSuchSystem = "setup.no-such-system";
/// A copy or a fetch is under way already: `setup.one-at-a-time`. Answered `409`.
inline constexpr std::string_view kReasonOneAtATime = "setup.one-at-a-time";
/// The drives' last request has not been taken up yet: `setup.request-refused`. Answered `409`.
inline constexpr std::string_view kReasonRequestRefused = "setup.request-refused";
/// The copy names no system: `setup.no-system-named`, in the record.
inline constexpr std::string_view kReasonNoSystemNamed = "setup.no-system-named";
/// The disk is in one of the NeXT's drives: `setup.machine-is-running`, in the record.
inline constexpr std::string_view kReasonMachineIsRunning = "setup.machine-is-running";
/// The system's disk is not on the card: `setup.system-is-not-here`, with its `name`, in the record.
inline constexpr std::string_view kReasonSystemIsNotHere = "setup.system-is-not-here";
/// The copy would leave too little room: `setup.no-room`, with `name`, `free` and `needed`, in the record.
inline constexpr std::string_view kReasonNoRoom = "setup.no-room";
/// The copy to put back is not in the folder of copies: `setup.no-such-copy`, in the record.
inline constexpr std::string_view kReasonNoSuchCopy = "setup.no-such-copy";
/// The copy could not be written whole: `setup.cannot-copy`, with `name`, in the record.
inline constexpr std::string_view kReasonCannotCopy = "setup.cannot-copy";
/// The system's archive could not be fetched or written to the card: `setup.cannot-fetch`, with `name`, in the record.
inline constexpr std::string_view kReasonCannotFetch = "setup.cannot-fetch";
/// The archive arrived with another size or digest than the table of systems names: `setup.not-what-was-expected`, with `name`, in the record.
inline constexpr std::string_view kReasonNotWhatWasExpected = "setup.not-what-was-expected";
/// The archive's disk could not be unpacked or written whole: `setup.cannot-unpack`, with `name`, in the record.
inline constexpr std::string_view kReasonCannotUnpack = "setup.cannot-unpack";
/// The archive holds no disk, or more than one: `setup.no-disk-in-the-archive`, with `name`, in the record.
inline constexpr std::string_view kReasonNoDiskInTheArchive = "setup.no-disk-in-the-archive";

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_DISKS_DISK_REASONS_HPP_
