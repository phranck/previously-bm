/**
 * @file kernel_upload.cpp
 * @brief A kernel sent as the body of one request: see `kernel_upload.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-kernel/kernel_upload.hpp"

#include "interface/admin-http/response_head.hpp"

namespace prvsly::admin {

void KernelUpload::Finish(Answer &answer) {
  if (m_pBlocks->Finish()) {
    answer.Succeed();
    return;
  }
  answer.Refuse(http::kStatusUnavailable, kReasonKernelNotKept);
}

}  // namespace prvsly::admin
