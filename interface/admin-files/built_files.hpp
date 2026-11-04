/**
 * @file built_files.hpp
 * @brief The files of the interface that the kernel was built with.
 *
 * `scripts/build/admin_files.py` writes the definition from the files of
 * `admin/web`, so only a kernel build has one. A test builds its own table.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FILES_BUILT_FILES_HPP_
#define PRVSLY_INTERFACE_ADMIN_FILES_BUILT_FILES_HPP_

#include "interface/admin-files/built_file.hpp"

#include <span>

namespace prvsly::admin {

/**
 * @brief Every file of the interface.
 * @return The files, one for each route, which live as long as the program.
 */
[[nodiscard]] std::span<const BuiltFile> BuiltFiles();

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FILES_BUILT_FILES_HPP_
