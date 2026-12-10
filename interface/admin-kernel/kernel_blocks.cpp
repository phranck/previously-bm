/**
 * @file kernel_blocks.cpp
 * @brief The one kernel on its way to the card: see `kernel_blocks.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-kernel/kernel_blocks.hpp"

#include <algorithm>

namespace prvsly::admin {

bool KernelBlocks::Begin() {
  m_nBlock = 0;
  m_bFailed = false;
  m_bBusy = m_pStore->Begin();
  return m_bBusy;
}

bool KernelBlocks::Flush() {
  if (!m_bFailed && m_nBlock > 0) {
    m_bFailed = !m_pStore->Append(std::span<const char>(m_Block).first(m_nBlock));
  }
  m_nBlock = 0;
  return !m_bFailed;
}

void KernelBlocks::Take(std::span<const char> bytes) {
  while (!bytes.empty()) {
    const std::size_t count = std::min(bytes.size(), m_Block.size() - m_nBlock);
    std::ranges::copy(bytes.first(count), std::span(m_Block).subspan(m_nBlock).begin());
    m_nBlock += count;
    bytes = bytes.subspan(count);
    if (m_nBlock == m_Block.size()) {
      static_cast<void>(Flush());  // A block the store could not keep fails the kernel, which Finish() answers once it is whole.
    }
  }
}

bool KernelBlocks::Finish() {
  m_bBusy = false;
  if (Flush() && m_pStore->Commit()) {
    return true;
  }
  m_pStore->Discard();
  return false;
}

void KernelBlocks::Abandon() {
  m_bBusy = false;
  m_nBlock = 0;
  m_pStore->Discard();
}

}  // namespace prvsly::admin
