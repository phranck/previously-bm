//
// work_queue_threads_test.cpp
//
// Tests the queue the cores take jobs from (core/concurrency/work_queue.hpp)
// with a thread on the host as each core, built with ThreadSanitizer, which
// reports any data race. One to eight workers take the jobs, as the Pi's
// cores besides the emulator's do, whatever their count:
//
//  - Draining: one producer pushes a hundred thousand items into a single
//    producer, single consumer queue and posts the job that drains it after
//    each push, as the sound's job is posted. The job never runs on two
//    workers at once, so the queue keeps its one consumer, and every item is
//    taken once and in order.
//  - Posting from many: two producers post four jobs over and over. No job
//    runs on two workers at once, and each job's last run comes after its
//    last post.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/concurrency/spsc_queue.hpp"
#include "core/concurrency/work_queue.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <thread>
#include <vector>

namespace {

using prvsly::test::Check;

/// The name the checks carry: `"work queue across threads"`.
constexpr const char *kName = "work queue across threads";
/// The workers' counts tested: one, the Pi's three (`CORES` less the
/// emulator's core), and more than any Pi has.
constexpr std::array<std::size_t, 5> kWorkerCounts = {1, 2, 3, 4, 8};
/// The items the draining check pushes: `100000`.
constexpr std::uint32_t kItems = 100000;
/// The places of the queue it drains: `128`.
constexpr std::size_t kItemPlaces = 128;
/// The places of the work queue: `8`, more than the jobs posted.
constexpr std::size_t kJobPlaces = 8;
/// The jobs the second check posts: `4`.
constexpr std::size_t kJobs = 4;
/// The producers of the second check: `2`.
constexpr std::size_t kProducers = 2;
/// The posts each producer makes of each job: `20000`.
constexpr std::uint32_t kPostsPerJob = 20000;

/// The work queue the checks post to.
using Queue = prvsly::WorkQueue<kJobPlaces>;

/** @brief Notes whether a job ever ran on two workers at once. */
class OverlapWatch {
public:
  /** @brief A run begins; it is an overlap if another one is going on. */
  void Begin() {
    if (m_nRunning.fetch_add(1, std::memory_order_acq_rel) != 0) {
      m_bOverlapped.store(true, std::memory_order_relaxed);
    }
  }

  /** @brief The run ends. */
  void End() { m_nRunning.fetch_sub(1, std::memory_order_acq_rel); }

  /**
   * @brief Whether two runs ever overlapped.
   * @return `true` if one began while another was going on.
   */
  [[nodiscard]] bool Overlapped() const { return m_bOverlapped.load(std::memory_order_relaxed); }

private:
  std::atomic<int> m_nRunning{0};        ///< The runs going on, `0` or more; `0` at the start.
  std::atomic<bool> m_bOverlapped{false}; ///< Whether two ever overlapped; `false` at the start.
};

/** @brief The job that drains an SPSC queue, its one consumer, and checks the order. */
class DrainJob final : public prvsly::Job {
public:
  /**
   * @brief The job for a queue.
   * @param items The queue it drains; it outlives the job.
   */
  explicit DrainJob(input::SpscQueue<std::uint32_t, kItemPlaces> &items) : m_pItems(&items) {}

  /** @brief Takes every item the queue holds, and notes one out of order. */
  void Run() override {
    m_Watch.Begin();
    for (std::optional<std::uint32_t> item = m_pItems->Pop(); item; item = m_pItems->Pop()) {
      m_bInOrder = m_bInOrder && *item == m_nNext;
      ++m_nNext;
    }
    m_Watch.End();
  }

  /**
   * @brief How many items it took.
   * @return From `0` up; read once the workers are done.
   */
  [[nodiscard]] std::uint32_t Taken() const { return m_nNext; }

  /**
   * @brief Whether they came in order.
   * @return `true` if each was the one after the last.
   */
  [[nodiscard]] bool InOrder() const { return m_bInOrder; }

  /**
   * @brief Whether two runs overlapped.
   * @return `true` if one began while another was going on.
   */
  [[nodiscard]] bool Overlapped() const { return m_Watch.Overlapped(); }

private:
  input::SpscQueue<std::uint32_t, kItemPlaces> *m_pItems; ///< The queue it drains; never null.
  std::uint32_t m_nNext = 0;                              ///< The item expected next, from `0` up; `0` at the start.
  bool m_bInOrder = true;                                 ///< Whether they came in order so far; `true` at the start.
  OverlapWatch m_Watch;                                   ///< Its runs.
};

/** @brief A job that remembers the post count it saw in its last run. */
class CountJob final : public prvsly::Job {
public:
  /** @brief A post is about to be made: counts it. */
  void WillPost() { m_nPosted.fetch_add(1, std::memory_order_release); }

  /** @brief Remembers the posts made before this run began. */
  void Run() override {
    m_Watch.Begin();
    m_nSeen = m_nPosted.load(std::memory_order_acquire);
    m_Watch.End();
  }

  /**
   * @brief Whether the last run saw every post.
   * @return `true` if it saw as many as were made; read once the workers are done.
   */
  [[nodiscard]] bool SawEveryPost() const { return m_nSeen == m_nPosted.load(std::memory_order_acquire); }

  /**
   * @brief Whether two runs overlapped.
   * @return `true` if one began while another was going on.
   */
  [[nodiscard]] bool Overlapped() const { return m_Watch.Overlapped(); }

private:
  std::atomic<std::uint32_t> m_nPosted{0}; ///< The posts counted, from `0` up; `0` at the start.
  std::uint32_t m_nSeen = 0;               ///< What the last run saw of it; `0` at the start.
  OverlapWatch m_Watch;                    ///< Its runs.
};

/**
 * @brief Starts workers that take jobs until told to stop, then run what is left.
 * @param queue The queue they take from.
 * @param count How many, from `1` up.
 * @param stop Set to stop them.
 * @return The workers' threads, to join.
 */
std::vector<std::thread> StartWorkers(Queue &queue, std::size_t count, const std::atomic<bool> &stop) {
  std::vector<std::thread> workers;
  workers.reserve(count);
  for (std::size_t worker = 0; worker < count; ++worker) {
    workers.emplace_back([&queue, &stop] {
      while (!stop.load(std::memory_order_acquire)) {
        if (!queue.RunOne()) {
          std::this_thread::yield();
        }
      }
      while (queue.RunOne()) {
      }
    });
  }
  return workers;
}

/**
 * @brief Stops the workers and waits for them.
 * @param workers Their threads.
 * @param stop The flag they read.
 */
void StopWorkers(std::vector<std::thread> &workers, std::atomic<bool> &stop) {
  stop.store(true, std::memory_order_release);
  for (std::thread &worker : workers) {
    worker.join();
  }
}

/**
 * @brief The draining check with a count of workers.
 * @param count The workers, from `1` up.
 */
void TestDraining(std::size_t count) {
  Queue queue;
  input::SpscQueue<std::uint32_t, kItemPlaces> items;
  DrainJob job(items);
  std::atomic<bool> stop{false};
  std::vector<std::thread> workers = StartWorkers(queue, count, stop);
  bool posted = true;
  for (std::uint32_t item = 0; item < kItems;) {
    if (items.Push(item)) {
      ++item;
      posted = queue.Post(job) && posted;
    } else {
      std::this_thread::yield();
    }
  }
  StopWorkers(workers, stop);
  Check(posted && job.Taken() == kItems && job.InOrder() && !items.Pop(), kName,
        "a drained queue gives each item once, in order, with any count of workers");
  Check(!job.Overlapped(), kName, "the draining job never runs on two workers at once");
}

/**
 * @brief The check with jobs posted by several producers, with a count of workers.
 * @param count The workers, from `1` up.
 */
void TestPostingFromMany(std::size_t count) {
  Queue queue;
  std::array<CountJob, kJobs> jobs{};
  std::atomic<bool> stop{false};
  std::vector<std::thread> workers = StartWorkers(queue, count, stop);
  std::vector<std::thread> producers;
  producers.reserve(kProducers);
  for (std::size_t producer = 0; producer < kProducers; ++producer) {
    producers.emplace_back([&queue, &jobs] {
      for (std::uint32_t post = 0; post < kPostsPerJob; ++post) {
        for (CountJob &job : jobs) {
          job.WillPost();
          // A competing producer may still be publishing. Retry until this
          // post is accepted, so no refusal is silently discarded.
          while (!queue.Post(job)) {
            std::this_thread::yield();
          }
        }
      }
    });
  }
  for (std::thread &producer : producers) {
    producer.join();
  }
  StopWorkers(workers, stop);
  bool saw = true;
  bool overlapped = false;
  for (const CountJob &job : jobs) {
    saw = saw && job.SawEveryPost();
    overlapped = overlapped || job.Overlapped();
  }
  Check(saw, kName, "each job's last run comes after its last post, with any count of workers");
  Check(!overlapped, kName, "no job runs on two workers at once");
}

}  // namespace

int main() {
  for (const std::size_t count : kWorkerCounts) {
    TestDraining(count);
    TestPostingFromMany(count);
  }
  return prvsly::test::Finish();
}
