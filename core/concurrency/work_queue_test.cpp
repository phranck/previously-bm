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

}  // namespace

int main() {
  TestAPostedJobRunsOnce();
  TestPostedTwiceRunsOnce();
  TestPostedWhileRunningRunsAgain();
  TestFirstPostedFirstRun();
  TestAFullQueueRefuses();
  return prvsly::test::Finish();
}
