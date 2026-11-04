/**
 * @file status_part.hpp
 * @brief A part of what the machine says about itself: the members a set of routes adds to `GET /api/status`.
 *
 * The status is one object, written by `MachineRoutes`, and every answer to a
 * change of the machine carries the same members beside what came of it, as
 * the Python service's `{"ok": ..., **told, **self._status()}` does. A set of
 * routes that knows something the status has to say, such as whether the
 * emulator runs (`interface/admin-emulator/emulator_routes.hpp`), is a part
 * of it, and an answer that carries the status asks for the whole of it
 * through the same interface.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_STATUS_PART_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_STATUS_PART_HPP_

#include "interface/admin-json/json_writer.hpp"

namespace prvsly::admin {

/** @brief Members of the machine's status. */
class StatusPart {
public:
  StatusPart() = default;
  StatusPart(const StatusPart &) = delete;
  StatusPart &operator=(const StatusPart &) = delete;
  StatusPart(StatusPart &&) = delete;
  StatusPart &operator=(StatusPart &&) = delete;
  virtual ~StatusPart() = default;

  /**
   * @brief Writes the members, each a key and its value, into an object that is open.
   * @param body The writer, inside the status's object; it is left there.
   */
  virtual void WriteStatus(json::Writer &body) const = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_STATUS_PART_HPP_
