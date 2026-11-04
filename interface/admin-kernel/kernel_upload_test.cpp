/**
 * @file kernel_upload_test.cpp
 * @brief Tests how a kernel arrives in pieces (`kernel_upload.hpp`): the order of the pieces, a restart, a piece sent again, a piece out of range, and a store that fails.
 *
 * The store is `MemoryKernelStore`, which keeps the pieces in memory and counts each call.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-kernel/kernel_upload.hpp"
#include "interface/admin-kernel/memory_kernel_store.hpp"

#include <cstddef>
#include <span>
#include <string_view>

namespace {

using prvsly::admin::kKernelBytesMax;
using prvsly::admin::KernelUpload;
using prvsly::admin::MemoryKernelStore;
using prvsly::admin::UploadResult;
using prvsly::test::Check;

constexpr const char *kName = "kernel upload";
constexpr std::string_view kKernel = "AAAABBBBCC";
constexpr std::size_t kPiece = 4;

/**
 * @brief A piece of the test kernel.
 * @param offset Where the piece begins.
 * @param length How long it is, cut short at the kernel's end.
 * @return The kernel's bytes there.
 */
std::string_view PieceOf(std::size_t offset, std::size_t length = kPiece) { return kKernel.substr(offset, length); }

/**
 * @brief Sends a piece of the test kernel.
 * @param upload The upload.
 * @param offset Where the piece begins.
 * @param length How long it is, cut short at the kernel's end.
 * @return What came of it.
 */
UploadResult Send(KernelUpload &upload, std::size_t offset, std::size_t length = kPiece) {
  const std::string_view piece = PieceOf(offset, length);
  return upload.Receive(offset, kKernel.size(), std::span<const char>(piece.data(), piece.size()));
}

void TestAWholeKernel() {
  MemoryKernelStore store;
  KernelUpload upload(store);
  Check(Send(upload, 0) == UploadResult::kStored && Send(upload, 4) == UploadResult::kStored, kName, "the pieces before the last are kept");
  Check(store.placed.empty() && store.commits == 0, kName, "and nothing is put in place yet");
  Check(Send(upload, 8) == UploadResult::kComplete, kName, "the last piece completes the kernel");
  Check(store.placed == kKernel && store.begins == 1 && store.commits == 1 && store.discards == 0, kName, "which is put in place once, whole, in the order it was sent");
  const std::string_view single = "XYZ";
  KernelUpload alone(store);
  Check(alone.Receive(0, single.size(), std::span<const char>(single.data(), single.size())) == UploadResult::kComplete && store.placed == single, kName,
        "a kernel of one piece is put in place by it");
}

void TestOutOfRange() {
  MemoryKernelStore store;
  KernelUpload upload(store);
  const std::string_view piece = PieceOf(0);
  const std::span<const char> bytes(piece.data(), piece.size());
  Check(upload.Receive(0, 0, bytes) == UploadResult::kBadRange && upload.Receive(0, kKernelBytesMax + 1, bytes) == UploadResult::kBadRange, kName,
        "a kernel of no bytes, or of more than the largest, is refused");
  Check(upload.Receive(0, kKernel.size(), {}) == UploadResult::kBadRange, kName, "an empty piece is refused");
  Check(upload.Receive(kKernel.size(), kKernel.size(), bytes) == UploadResult::kBadRange && upload.Receive(8, kKernel.size(), bytes) == UploadResult::kBadRange, kName,
        "a piece that begins at the end, or reaches past it, is refused");
  Check(upload.Receive(0, kKernelBytesMax, bytes) == UploadResult::kStored, kName, "a kernel of the largest length is taken");
  Check(store.begins == 1, kName, "and only that one began a kernel");
}

void TestOutOfOrder() {
  MemoryKernelStore store;
  KernelUpload upload(store);
  Check(Send(upload, 4) == UploadResult::kOutOfOrder && store.begins == 0, kName, "a piece with no kernel begun is out of order, and begins none");
  Check(Send(upload, 0) == UploadResult::kStored, kName, "the first piece begins one");
  Check(Send(upload, 8) == UploadResult::kOutOfOrder, kName, "a piece that skips one is out of order");
  const std::string_view piece = PieceOf(4);
  Check(upload.Receive(4, kKernel.size() + 1, std::span<const char>(piece.data(), piece.size())) == UploadResult::kOutOfOrder, kName,
        "a piece that names another length is out of order");
  Check(Send(upload, 4) == UploadResult::kStored && Send(upload, 8) == UploadResult::kComplete && store.placed == kKernel, kName, "the pieces in order still complete it");
}

void TestARestart() {
  MemoryKernelStore store;
  KernelUpload upload(store);
  Check(Send(upload, 0) == UploadResult::kStored, kName, "a kernel is begun");
  Check(Send(upload, 0) == UploadResult::kStored && store.begins == 2 && store.discards == 1 && store.kept == PieceOf(0), kName,
        "a piece at 0 begins it afresh and drops the pieces of the first try");
  Check(Send(upload, 4) == UploadResult::kStored && Send(upload, 8) == UploadResult::kComplete && store.placed == kKernel, kName, "and the second try completes");
  Check(Send(upload, 0) == UploadResult::kStored && store.begins == 3, kName, "a kernel begun after a complete one is a new kernel");
}

void TestAPieceSentAgain() {
  MemoryKernelStore store;
  KernelUpload upload(store);
  Check(Send(upload, 0) == UploadResult::kStored && Send(upload, 4) == UploadResult::kStored, kName, "two pieces are kept");
  Check(Send(upload, 4) == UploadResult::kStored && store.kept == PieceOf(0, kPiece * 2), kName, "the last piece sent again is answered as kept, and kept once");
  Check(Send(upload, 0) == UploadResult::kStored && store.begins == 2, kName, "a first piece sent again begins afresh, which is the same as having kept it");
  Check(Send(upload, 4) == UploadResult::kStored && Send(upload, 8) == UploadResult::kComplete, kName, "the kernel completes");
  Check(Send(upload, 8) == UploadResult::kComplete && store.commits == 1, kName, "the final piece sent again is answered as complete, and puts nothing in place twice");
  Check(Send(upload, 4) == UploadResult::kOutOfOrder, kName, "an earlier piece sent again after that is out of order");
}

void TestAStoreThatFails() {
  MemoryKernelStore refuses;
  refuses.begin_fails = true;
  KernelUpload first(refuses);
  Check(Send(first, 0) == UploadResult::kStoreFailed && Send(first, 4) == UploadResult::kOutOfOrder, kName, "a store that cannot begin fails the first piece, and no piece follows it");

  MemoryKernelStore full;
  KernelUpload second(full);
  Check(Send(second, 0) == UploadResult::kStored, kName, "a piece is kept");
  full.append_fails = true;
  Check(Send(second, 4) == UploadResult::kStoreFailed && full.discards == 1, kName, "a store that cannot keep a piece fails it and drops the kernel");
  full.append_fails = false;
  Check(Send(second, 4) == UploadResult::kOutOfOrder, kName, "which then has to be sent again from 0");

  MemoryKernelStore stuck;
  KernelUpload third(stuck);
  Check(Send(third, 0) == UploadResult::kStored && Send(third, 4) == UploadResult::kStored, kName, "pieces are kept");
  stuck.commit_fails = true;
  Check(Send(third, 8) == UploadResult::kStoreFailed && stuck.placed.empty() && stuck.discards == 1, kName, "a store that cannot put the kernel in place fails the last piece and drops it");
  Check(Send(third, 8) == UploadResult::kOutOfOrder, kName, "and the last piece sent again is not taken for a complete kernel");
}

}  // namespace

int main() {
  TestAWholeKernel();
  TestOutOfRange();
  TestOutOfOrder();
  TestARestart();
  TestAPieceSentAgain();
  TestAStoreThatFails();
  return prvsly::test::Finish();
}
