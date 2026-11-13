/**
 * @file shared_files.cpp
 * @brief The turn at the files on the card that both the admin and the
 *        emulator write: see `shared_files.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/storage/shared_files.hpp"

namespace prvsly {

namespace {

/// The one flag of the turn; clear, nobody holding it, at the start.
std::atomic_flag s_SharedFilesBusy;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one turn both sides take, see the header

}  // namespace

std::atomic_flag &SharedFilesTurn() { return s_SharedFilesBusy; }

}  // namespace prvsly
