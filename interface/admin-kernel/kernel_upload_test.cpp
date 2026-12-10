/**
 * @file kernel_upload_test.cpp
 * @brief Tests how a kernel arrives as the body of one request (`kernel_upload.hpp`, `kernel_blocks.hpp`): the blocks the store is handed, the answer once the body is whole, a store that fails, an upload that is dropped, and one kernel at a time for everybody who shares the blocks.
 *
 * The store is `MemoryKernelStore`, which keeps the blocks in memory and counts each call.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-frame/answer.hpp"
#include "interface/admin-frame/connection.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-kernel/kernel_blocks.hpp"
#include "interface/admin-kernel/kernel_upload.hpp"
#include "interface/admin-kernel/memory_kernel_store.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::Answer;
using prvsly::admin::kAnswerBodyBytesMax;
using prvsly::admin::kKernelBlockBytes;
using prvsly::admin::KernelBlocks;
using prvsly::admin::KernelUpload;
using prvsly::admin::MemoryKernelStore;
using prvsly::test::Check;

constexpr const char *kName = "kernel upload";
constexpr int kOk = 200;           ///< HTTP's OK.
constexpr int kUnavailable = 503;  ///< HTTP's Service Unavailable.
/// The bytes of a piece as a socket hands it over: `1460`, one segment of a TCP connection over Ethernet.
constexpr std::size_t kSegmentBytes = 1460;
/// The bytes of the test kernel beyond its whole blocks: `100`, so the last block is a short one.
constexpr std::size_t kTailBytes = 100;
/// The byte at a place of the test kernel: the place modulo this prime, so a block that is cut, repeated or out of order shows.
constexpr std::size_t kPattern = 251;
/// The whole blocks of the test kernel: `2`.
constexpr std::size_t kWholeBlocks = 2;

/** @brief The test kernel: two whole blocks and a short one. @return Its bytes. */
std::string TestKernel() {
  std::string kernel(kWholeBlocks * kKernelBlockBytes + kTailBytes, '\0');
  for (std::size_t place = 0; place < kernel.size(); ++place) {
    kernel.at(place) = static_cast<char>(place % kPattern);
  }
  return kernel;
}

/**
 * @brief Gives an upload a kernel in the pieces a socket hands over.
 * @param upload The upload, begun.
 * @param kernel The kernel.
 */
void SendInSegments(KernelUpload &upload, std::string_view kernel) {
  for (std::size_t at = 0; at < kernel.size(); at += kSegmentBytes) {
    const std::string_view piece = kernel.substr(at, kSegmentBytes);
    upload.Take(std::span<const char>(piece.data(), piece.size()));
  }
}

/** @brief An answer and its buffer. */
struct Answered {
  std::array<char, kAnswerBodyBytesMax> body{};  ///< The answer's JSON buffer.
  Answer answer{body};                           ///< The answer.
};

void TestAKernelInBlocks() {
  MemoryKernelStore store;
  KernelBlocks blocks(store);
  KernelUpload upload(blocks);
  const std::string kernel = TestKernel();
  Check(!upload.Busy() && upload.Begin() && upload.Busy(), kName, "an upload begins a kernel and is busy with it");
  SendInSegments(upload, kernel);
  Check(store.blocks.size() == kWholeBlocks && std::ranges::all_of(store.blocks, [](std::size_t size) { return size == kKernelBlockBytes; }) && store.commits == 0, kName,
        "the store is handed each block once it is full, however small the pieces, and nothing is put in place yet");
  Answered answered;
  upload.Finish(answered.answer);
  Check(store.blocks.size() == kWholeBlocks + 1 && store.blocks.back() == kTailBytes, kName, "the end of the body hands over the short last block");
  Check(store.placed == kernel && store.begins == 1 && store.commits == 1 && store.discards == 0, kName, "and puts the kernel in place once, whole and in order");
  Check(answered.answer.Status() == kOk && answered.answer.Reason().empty() && !upload.Busy(), kName, "the answer is ok, and the upload takes the next kernel");
}

void TestAStoreThatCannotBegin() {
  MemoryKernelStore store;
  store.begin_fails = true;
  KernelBlocks blocks(store);
  KernelUpload upload(blocks);
  Check(!upload.Begin() && !upload.Busy(), kName, "a store that cannot begin a kernel begins none, and the upload is not busy");
}

void TestABlockTheStoreCannotKeep() {
  MemoryKernelStore store;
  KernelBlocks blocks(store);
  KernelUpload upload(blocks);
  const std::string kernel = TestKernel();
  Check(upload.Begin(), kName, "a kernel is begun");
  store.append_fails = true;
  SendInSegments(upload, kernel);
  Check(store.blocks.size() == 1, kName, "after a block the store could not keep, the rest of the body is taken and dropped");
  Answered answered;
  upload.Finish(answered.answer);
  Check(answered.answer.Status() == kUnavailable && answered.answer.Reason() == prvsly::admin::kReasonKernelNotKept, kName, "the answer says the card could not keep the kernel");
  Check(store.placed.empty() && store.commits == 0 && store.discards == 1 && !upload.Busy(), kName, "nothing is put in place, the kernel begun is dropped, and the upload is free");
}

void TestAKernelTheStoreCannotPutInPlace() {
  MemoryKernelStore store;
  store.commit_fails = true;
  KernelBlocks blocks(store);
  KernelUpload upload(blocks);
  Check(upload.Begin(), kName, "a kernel is begun");
  SendInSegments(upload, TestKernel());
  Answered answered;
  upload.Finish(answered.answer);
  Check(answered.answer.Status() == kUnavailable && answered.answer.Reason() == prvsly::admin::kReasonKernelNotKept && store.placed.empty() && store.discards == 1, kName,
        "a kernel the store cannot put in place is answered as not kept and dropped");
}

void TestAnUploadThatIsDropped() {
  MemoryKernelStore store;
  KernelBlocks blocks(store);
  KernelUpload upload(blocks);
  const std::string kernel = TestKernel();
  Check(upload.Begin(), kName, "a kernel is begun");
  upload.Take(std::span<const char>(kernel.data(), kSegmentBytes));
  upload.Abandon();
  Check(store.discards == 1 && store.commits == 0 && store.placed.empty() && !upload.Busy(), kName, "a connection that ends before the body is whole drops the kernel, and the upload is free");
  Check(upload.Begin(), kName, "the next kernel is begun afresh");
  SendInSegments(upload, kernel);
  Answered answered;
  upload.Finish(answered.answer);
  Check(answered.answer.Status() == kOk && store.placed == kernel, kName, "and holds none of the bytes of the one dropped");
}

/** @brief Checks that two uploads over one kernel on its way see each other's, as the download of a release and the route share it. */
void TestOneKernelAtATime() {
  MemoryKernelStore store;
  KernelBlocks blocks(store);
  KernelUpload first(blocks);
  KernelUpload second(blocks);
  Check(first.Begin() && second.Busy(), kName, "a kernel begun through one upload makes every other upload over the same blocks busy");
  Check(blocks.Finish() && !second.Busy() && store.begins == 1, kName, "once it is finished, no upload is busy and the next kernel may begin");
}

}  // namespace

int main() {
  TestAKernelInBlocks();
  TestAStoreThatCannotBegin();
  TestABlockTheStoreCannotKeep();
  TestAKernelTheStoreCannotPutInPlace();
  TestAnUploadThatIsDropped();
  TestOneKernelAtATime();
  return prvsly::test::Finish();
}
