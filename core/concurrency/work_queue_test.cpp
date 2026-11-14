//
// work_queue_test.cpp
//
// Tests of core/concurrency/work_queue.hpp on one thread: an empty queue runs
// nothing, a posted job runs once, a job posted again before it runs runs
// once, a job posted while it runs runs once more, the jobs run in the order
// they were posted, and a full queue refuses a job, which a later post with
// room takes. work_queue_threads_test.cpp runs it across threads.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/concurrency/work_queue.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstddef>

namespace {

using prvsly::test::Check;

/// The name the checks carry: `"work queue"`.
constexpr const char *kName = "work queue";
/// The places of the queues tested here: `4`.
constexpr std::size_t kPlaces = 4;
/// The most runs a `RecordingJob` records: `8`, more than any check here makes.
constexpr std::size_t kRunsRecorded = 8;

/** @brief Where the jobs of one check write down who ran, in order. */
struct RunLog {
  /// The jobs' marks in the order they ran; `0` where none ran yet.
  std::array<int, kRunsRecorded> marks{};
  /// How many ran, from `0` to `kRunsRecorded`; `0` at the start. A run past the last place is counted and not written.
  std::size_t count = 0;
};

/** @brief A job that writes its mark into a log each time it runs, and can post itself again from its first run. */
class RecordingJob final : public prvsly::Job {
public:
  /**
   * @brief A job with its mark.
   * @param log Where its runs go; it outlives the job.
   * @param mark What it writes there, any.
   */
  RecordingJob(RunLog &log, int mark) : m_pLog(&log), m_nMark(mark) {}

  /**
   * @brief Lets the first run post the job again on a queue, as a producer does while the job runs.
   * @param queue The queue; `nullptr`, the default, posts nothing.
   */
  void PostAgainFrom(prvsly::WorkQueue<kPlaces> *queue) { m_pRepost = queue; }

  /** @brief Writes the mark, then posts the job again once if `PostAgainFrom()` named a queue. */
  void Run() override {
    if (m_pLog->count < m_pLog->marks.size()) {
      m_pLog->marks.at(m_pLog->count) = m_nMark;
    }
    ++m_pLog->count;
    if (m_pRepost != nullptr) {
      prvsly::WorkQueue<kPlaces> *queue = m_pRepost;
      m_pRepost = nullptr;
      static_cast<void>(queue->Post(*this));
    }
  }

private:
  RunLog *m_pLog;                                  ///< Where its runs go; never null.
  int m_nMark;                                     ///< What it writes there.
  prvsly::WorkQueue<kPlaces> *m_pRepost = nullptr; ///< The queue the next run posts it to; `nullptr` at the start, none.
};

/** @brief An empty queue runs nothing, and a posted job runs once. */
void TestAPostedJobRunsOnce() {
  prvsly::WorkQueue<kPlaces> queue;
  RunLog log;
  RecordingJob job(log, 1);
  Check(!queue.RunOne(), kName, "an empty queue runs nothing");
  Check(job.Idle(), kName, "a new job is idle");
  Check(queue.Post(job) && !job.Idle(), kName, "a queued job is not idle");
  Check(queue.RunOne() && job.Idle() && !queue.RunOne() && log.count == 1, kName,
        "a posted job runs once and is idle afterwards");
}

/** @brief A job posted again before it ran is in the queue once, and runs once. */
void TestPostedTwiceRunsOnce() {
  prvsly::WorkQueue<kPlaces> queue;
  RunLog log;
  RecordingJob job(log, 1);
  Check(queue.Post(job) && queue.Post(job), kName, "a queued job is taken again");
  Check(queue.RunOne() && !queue.RunOne() && log.count == 1, kName, "a job posted twice before it runs runs once");
}

/** @brief A job posted while it runs runs once more, after the run that was going on. */
void TestPostedWhileRunningRunsAgain() {
  prvsly::WorkQueue<kPlaces> queue;
  RunLog log;
  RecordingJob job(log, 1);
  job.PostAgainFrom(&queue);
  Check(queue.Post(job) && queue.RunOne() && log.count == 1, kName, "the first run posts the job again");
  Check(queue.RunOne() && !queue.RunOne() && log.count == 2, kName, "a job posted while it runs runs once more");
}

/** @brief The jobs run in the order they were posted. */
void TestFirstPostedFirstRun() {
  prvsly::WorkQueue<kPlaces> queue;
  RunLog log;
  RecordingJob first(log, 1);
  RecordingJob second(log, 2);
  RecordingJob third(log, 3);
  Check(queue.Post(second) && queue.Post(first) && queue.Post(third), kName, "three jobs posted");
  while (queue.RunOne()) {
  }
  Check(log.count == 3 && log.marks.at(0) == 2 && log.marks.at(1) == 1 && log.marks.at(2) == 3, kName,
        "the jobs run in the order they were posted");
}

/** @brief A full queue refuses a job, which stays out of it until a later post finds room. */
void TestAFullQueueRefuses() {
  prvsly::WorkQueue<kPlaces> queue;
  RunLog log;
  std::array<RecordingJob, kPlaces> held{{{log, 1}, {log, 1}, {log, 1}, {log, 1}}};
  bool all = true;
  for (RecordingJob &job : held) {
    all = all && queue.Post(job);
  }
  RecordingJob refused(log, 2);
  Check(all && !queue.Post(refused), kName, "a queue holds as many jobs as it has places, then refuses");
  Check(queue.RunOne() && queue.Post(refused), kName, "a refused job is taken once there is room");
  while (queue.RunOne()) {
  }
  Check(log.count == kPlaces + 1 && log.marks.at(kPlaces) == 2, kName, "the refused job ran once, after the others");
}

prvsly::WorkQueue<kPlaces> *s_HookQueue = nullptr;  ///< The queue whose first push is suspended.
bool s_SecondPost = false;                         ///< What the nested second post returned.

/** @brief Posts the same job again while its first push is suspended, then fails that push. */
bool FailFirstPost(prvsly::Job &job) {
  s_SecondPost = s_HookQueue->Post(job);
  return false;
}

/** @brief A failed push must not let a nested producer acknowledge a lost post. */
void TestFailedPushCannotAcknowledgeALostPost() {
  prvsly::WorkQueue<kPlaces> queue;
  RunLog log;
  std::array<RecordingJob, kPlaces> held{{{log, 1}, {log, 1}, {log, 1}, {log, 1}}};
  for (RecordingJob &job : held) {
    Check(queue.Post(job), kName, "a job fills the queue before the interleaving");
  }
  RecordingJob posted(log, 2);
  s_HookQueue = &queue;
  prvsly::test::WorkQueuePushHook = FailFirstPost;
  const bool first = queue.Post(posted);
  prvsly::test::WorkQueuePushHook = nullptr;
  Check(!first && !s_SecondPost && posted.Idle(), kName,
        "the nested post is not acknowledged unless its job is queued or certain to rerun");
  Check(queue.RunOne(), kName, "the queue makes room after the failed post");
  Check(queue.Post(posted), kName, "a later post with room is accepted");
  while (queue.RunOne()) {
  }
  Check(log.count > 1 && log.marks.at(log.count - 1) == 2, kName, "and that accepted retry really runs");
  s_HookQueue = nullptr;
}

/** @brief Fails a requeue without making another post. */
bool FailRequeue(prvsly::Job &job) {
  static_cast<void>(job);
  return false;
}

/** @brief A failed requeue keeps the job running at once instead of losing it. */
void TestFailedRequeueRunsAgainAtOnce() {
  prvsly::WorkQueue<kPlaces> queue;
  RunLog log;
  RecordingJob job(log, 1);
  job.PostAgainFrom(&queue);
  Check(queue.Post(job), kName, "the job is queued before its requeue failure");
  prvsly::test::WorkQueuePushHook = FailRequeue;
  Check(queue.RunOne(), kName, "the first run and its requested rerun both happen");
  prvsly::test::WorkQueuePushHook = nullptr;
  Check(log.count == 2 && job.Idle() && !queue.RunOne(), kName,
        "the failed requeue runs the job again at once and leaves no queued copy");
}

}  // namespace

namespace prvsly::test {
bool (*WorkQueuePushHook)(Job &job) = nullptr;
}  // namespace prvsly::test

int main() {
  TestAPostedJobRunsOnce();
  TestPostedTwiceRunsOnce();
  TestPostedWhileRunningRunsAgain();
  TestFirstPostedFirstRun();
  TestAFullQueueRefuses();
  TestFailedPushCannotAcknowledgeALostPost();
  TestFailedRequeueRunsAgainAtOnce();
  return prvsly::test::Finish();
}
