/**
 * @file setup_fields.hpp
 * @brief What `GET /api/setup` answers: which systems there are, which are on the card and which one the machine boots, the room left, and the job under way.
 *
 * The fields are the Python admin's (`Handler._setup` in
 * phranck/previously's `admin/previously/server.py`), and the copy routes add
 * them to their outcome as the Python admin does. On the device the emulator
 * is part of the kernel, so `emulator` says it is there, in the kernel's
 * version, with nothing newer to install. `capabilities` is what the status
 * says as well (`Capabilities`), so the Installer reads from either answer
 * whether it may ask for an installation. Pure but for the store it is given,
 * so `disk_routes_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_DISKS_SETUP_FIELDS_HPP_
#define PRVSLY_INTERFACE_ADMIN_DISKS_SETUP_FIELDS_HPP_

#include "core/next/next_folder.hpp"
#include "interface/admin-disks/disk_store.hpp"
#include "interface/admin-disks/job_record.hpp"
#include "interface/admin-frame/capabilities.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <string_view>

namespace prvsly::admin {

/**
 * @brief Writes the fields of `GET /api/setup` as the members of an object that is open: `systems`, `default`, `emulator`, `needs`, `room`, `progress` and `capabilities`.
 * @param out The writer, inside an object.
 * @param store The machine.
 * @param slots The NeXT's drives, which say the disk it boots.
 * @param job The record of the job under way or of the last one, written as `progress`; `nullptr` before the first, which writes `null`.
 * @param version The kernel's version, which the emulator built into it has.
 * @param scratch Where the card's folders are listed; its rows are lost.
 * @param capabilities What the admin's routes offer, written as `capabilities` (`Capabilities::WriteMember()`).
 */
void WriteSetupFields(json::Writer &out, DiskStore &store, const Slots &slots, const JobRecord *job, std::string_view version, next::CardFolder &scratch,
                      const Capabilities &capabilities);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_DISKS_SETUP_FIELDS_HPP_
