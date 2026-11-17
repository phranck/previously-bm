/**
 * @file kernel_upload.cpp
 * @brief A kernel on its way to the card: see `kernel_upload.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-kernel/kernel_upload.hpp"

#include "interface/admin-http/response_head.hpp"

#include <algorithm>

namespace prvsly::admin {

bool KernelUpload::Begin() {
  m_nBlock = 0;
  m_bFailed = false;
  m_bBusy = m_pStore->Begin();
  return m_bBusy;
}

bool KernelUpload::Flush() {
  if (!m_bFailed && m_nBlock > 0) {
    m_bFailed = !m_pStore->Append(std::span<const char>(m_Block).first(m_nBlock));
  }
  m_nBlock = 0;
  return !m_bFailed;
}

void KernelUpload::Take(std::span<const char> bytes) {
  while (!bytes.empty()) {
    const std::size_t count = std::min(bytes.size(), m_Block.size() - m_nBlock);
    std::ranges::copy(bytes.first(count), m_Block.begin() + static_cast<std::ptrdiff_t>(m_nBlock));
    m_nBlock += count;
    bytes = bytes.subspan(count);
    if (m_nBlock == m_Block.size()) {
      static_cast<void>(Flush());  // A block the store could not keep fails the kernel, which Finish() answers once the body is through.
    }
  }
}

void KernelUpload::Finish(Answer &answer) {
  m_bBusy = false;
  if (Flush() && m_pStore->Commit()) {
    answer.Succeed();
    return;
  }
  m_pStore->Discard();
  answer.Refuse(http::kStatusUnavailable, kReasonKernelNotKept);
}

void KernelUpload::Abandon() {
  m_bBusy = false;
  m_nBlock = 0;
  m_pStore->Discard();
}

}  // namespace prvsly::admin
