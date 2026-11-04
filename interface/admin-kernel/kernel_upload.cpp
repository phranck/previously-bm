/**
 * @file kernel_upload.cpp
 * @brief A kernel that arrives in pieces: see `kernel_upload.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-kernel/kernel_upload.hpp"

namespace prvsly::admin {

void KernelUpload::Abandon() {
  m_pStore->Discard();
  m_bActive = false;
  m_bHaveLast = false;
}

UploadResult KernelUpload::Receive(std::size_t offset, std::size_t total, std::span<const char> bytes) {
  if (total == 0 || total > kKernelBytesMax || bytes.empty() || offset >= total || bytes.size() > total - offset) {
    return UploadResult::kBadRange;
  }
  if (offset == 0) {
    if (m_bActive) {
      Abandon();
    }
    if (!m_pStore->Begin()) {
      Abandon();
      return UploadResult::kStoreFailed;
    }
    m_bActive = true;
    m_nTotal = total;
    m_nNext = 0;
    m_bHaveLast = false;
  } else if (m_bHaveLast && total == m_nTotal && offset == m_nLastOffset && bytes.size() == m_nLastLength) {
    return m_bActive ? UploadResult::kStored : UploadResult::kComplete;
  } else if (!m_bActive || total != m_nTotal || offset != m_nNext) {
    return UploadResult::kOutOfOrder;
  }
  if (!m_pStore->Append(bytes)) {
    Abandon();
    return UploadResult::kStoreFailed;
  }
  m_nLastOffset = offset;
  m_nLastLength = bytes.size();
  m_bHaveLast = true;
  m_nNext = offset + bytes.size();
  if (m_nNext < total) {
    return UploadResult::kStored;
  }
  m_bActive = false;
  if (!m_pStore->Commit()) {
    Abandon();
    return UploadResult::kStoreFailed;
  }
  return UploadResult::kComplete;
}

}  // namespace prvsly::admin
