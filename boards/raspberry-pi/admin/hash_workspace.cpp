/**
 * @file hash_workspace.cpp
 * @brief The working memory of the password hash: see `hash_workspace.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/hash_workspace.hpp"

#include "interface/admin-crypto/scrypt.hpp"

#include <new>

namespace prvsly {

HashWorkspace::HashWorkspace() {
  const std::size_t bytes = crypto::ScryptWorkspaceBytes({});
  // `new` without the nothrow tag would stop the Pi where this must answer.
  m_pBytes.reset(new (std::nothrow) std::uint8_t[bytes]);  // NOLINT(cppcoreguidelines-owning-memory,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays): see the member
  m_nBytes = m_pBytes ? bytes : 0;
}

}  // namespace prvsly
