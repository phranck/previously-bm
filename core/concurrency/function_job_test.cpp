//
// function_job_test.cpp
//
// Tests the job that calls one function on a worker, and stays busy until
// that function has returned.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/concurrency/function_job.hpp"
#include "core/concurrency/work_queue.hpp"
#include "core/testing/check.hpp"

namespace {

using prvsly::test::Check;

constexpr const char *kName = "function job";
constexpr unsigned kStep = 7;

void AddStep(void *context) { *static_cast<unsigned *>(context) += kStep; }

}  // namespace

int main() {
  prvsly::WorkQueue<2> queue;
  unsigned count = 3;
  prvsly::FunctionJob job(AddStep, &count);
  Check(job.Idle() && !queue.RunOne() && count == 3, kName, "a new job is idle and no queue runs it without a post");
  Check(queue.Post(job) && !job.Idle(), kName, "a posted job blocks the next frame until it ran");
  Check(queue.RunOne() && job.Idle() && count == 3 + kStep, kName, "the job calls its function once and is idle afterwards");
  Check(!queue.RunOne() && count == 3 + kStep, kName, "nothing runs again without another post");
  return prvsly::test::Finish();
}
