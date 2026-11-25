/**
 * @file read_outcome.hpp
 * @brief What a read of a file the admin keeps found: the file whole, no file, or a file that could not be read.
 *
 * Every store the admin's routes are handed answers a read with it: the
 * machine's two files (`interface/admin-machine/machine_store.hpp`) and the
 * software catalog's file of changes
 * (`interface/admin-software/software_store.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_READ_OUTCOME_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_READ_OUTCOME_HPP_

#include <cstdint>

namespace prvsly::admin {

/** @brief What a read of a stored file found. */
enum class ReadOutcome : std::uint8_t {
  kFound,   ///< The file was read whole into the text.
  kAbsent,  ///< There is no such file, which is not an error: the text is left as it was.
  kFailed,  ///< The file is there and could not be read whole, so the text is left as it was.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_READ_OUTCOME_HPP_
