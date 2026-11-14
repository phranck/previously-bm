/**
 * @file work_queue.hpp
 * @brief The jobs that run beside the emulator, and the one queue every core
 *        but the emulator's takes them from.
 *
 * The emulator keeps one core for itself, and the work it hands off goes into
 * one queue: the sound's gain and device write, for one. Any core posts a job,
 * and every worker takes the oldest from the same queue, however many workers
 * there are. The board decides which cores work and how many it has: on the
 * Pi, every core Circle starts (`CORES`) but the emulator's.
 *
 * A job is in the queue once at most, and never runs on two workers at once.
 * A post while the job waits in the queue adds nothing, since the run to come
 * sees what was posted. A post while it runs has it run once more afterwards.
 * So a job that empties a single producer, single consumer queue
 * (`spsc_queue.hpp`) stays that queue's one consumer, whichever worker runs
 * it.
 *
 * The queue is the bounded queue for many producers and many consumers of
 * Dmitry Vyukov ("Bounded MPMC queue", 1024cores.net): each place has a
 * sequence that says whose turn it is, a writer claims a place by moving the
 * enqueue count and publishes the job with a release store of its sequence,
 * and a reader claims it by moving the dequeue count and frees it with a
 * release store of the sequence one lap on. Every change of a job's state is
 * a read-modify-write with acquire and release, so what a poster wrote before
 * the post is seen by the run that follows it (SEI CERT CON02-C rules out
 * `volatile` and bare barriers for it). Nothing allocates.
 *
 * Pure, the host tests (`scripts/build/host_tests.mk`) cover it:
 * `work_queue_test.cpp` on one thread and `work_queue_threads_test.cpp` with
 * one to eight workers under ThreadSanitizer.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_CONCURRENCY_WORK_QUEUE_HPP_
#define PRVSLY_CORE_CONCURRENCY_WORK_QUEUE_HPP_

#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace prvsly {

template <std::size_t Places>
class WorkQueue;

/**
 * @brief A piece of work a worker runs: what `Run()` does.
 *
 * A job lives as long as any queue it is posted to, and is not copied or
 * moved, since the queue holds its address.
 */
class Job {
public:
  Job() = default;
  Job(const Job &) = delete;
  Job &operator=(const Job &) = delete;
  Job(Job &&) = delete;
  Job &operator=(Job &&) = delete;

  /**
   * @brief Whether the job is neither queued nor running; any core.
   * @return `true` in `State::Idle`, when no worker uses the job; `false`
   *         while it is queued or runs.
   */
  [[nodiscard]] bool Idle() const { return m_State.load(std::memory_order_acquire) == State::Idle; }

  /**
   * @brief The work, on the worker that took the job.
   *
   * It sees everything written before the post it runs for. It never runs on
   * two workers at once, and it may post itself or other jobs.
   */
  virtual void Run() = 0;

protected:
  /** @brief Ends the job; nothing deletes one through a `Job` pointer. */
  ~Job() = default;

private:
  template <std::size_t Places>
  friend class WorkQueue;

  /** @brief Where the job is, which only the queue changes. */
  enum class State : std::uint8_t {
    Idle,     ///< Neither queued nor running: a post queues it. The state at the start.
    Posting,  ///< A post is deciding its queue insertion; another post is refused rather than acknowledged early.
    Queued,   ///< In the queue, not running: a post adds nothing.
    Running,  ///< Running on a worker: a post has it run once more afterwards.
    Again,    ///< Running, posted meanwhile: it is queued again when the run ends.
  };

  /// Where the job is; `State::Idle` at the start.
  std::atomic<State> m_State{State::Idle};
};

#ifdef PRVSLY_WORK_QUEUE_TEST_HOOK
namespace test {
/// A test-only suspension and failure point before a queue insertion.
extern bool (*WorkQueuePushHook)(Job &job);
}  // namespace test
#endif

/**
 * @brief The queue of jobs, for any number of cores that post and any number
 *        that take.
 * @tparam Places Its places, a power of two from `2` up: it holds that many
 *         jobs. It needs one place for each job posted to it, since a job is in
 *         it once at most; a job beyond them is refused.
 */
template <std::size_t Places>
class WorkQueue {
  static_assert(Places >= 2 && std::has_single_bit(Places), "a work queue's places are a power of two from 2 up");

public:
  /** @brief An empty queue: each place's sequence is its index, the turn of the first writer to reach it. */
  WorkQueue() {
    for (std::size_t index = 0; index < Places; ++index) {
      m_Places.at(index).sequence.store(index, std::memory_order_relaxed);
    }
  }

  WorkQueue(const WorkQueue &) = delete;
  WorkQueue &operator=(const WorkQueue &) = delete;
  WorkQueue(WorkQueue &&) = delete;
  WorkQueue &operator=(WorkQueue &&) = delete;
  ~WorkQueue() = default;

  /**
   * @brief Asks for a job to run; any core.
   *
   * An idle job goes into the queue. A queued job stays where it is, and a
   * running one runs once more when its run ends. Either way the run to come
   * sees what the caller wrote before this.
   *
   * @param job The job; it outlives the queue.
   * @return `true` once the job will run; `false` if another producer is still
   *         publishing it, or if it was idle and the queue is full. A caller can
   *         retry either refusal. There is no success before the job is queued
   *         or guaranteed to rerun.
   */
  bool Post(Job &job) {
    Job::State state = job.m_State.load(std::memory_order_acquire);
    for (;;) {
      if (state == Job::State::Posting) {
        return false;
      }
      const Job::State next = state == Job::State::Idle ? Job::State::Posting : Posted(state);
      if (job.m_State.compare_exchange_weak(state, next, std::memory_order_acq_rel, std::memory_order_acquire)) {
        if (state != Job::State::Idle) {
          return true;
        }
        if (Push(job)) {
          return true;
        }
        job.m_State.exchange(Job::State::Idle, std::memory_order_acq_rel);
        return false;
      }
    }
  }

  /**
   * @brief Takes the oldest job and runs it; a worker.
   *
   * A job posted while it ran goes to the back of the queue, or, if the queue
   * has no room for it, runs again here at once.
   *
   * @return `true` if a job ran; `false` if the queue was empty.
   */
  bool RunOne() {
    Job *job = Pop();
    if (job == nullptr) {
      return false;
    }
    // Each change is an exchange, which reads the last post's state with
    // acquire, so the run sees what every post before it wrote.
    job->m_State.exchange(Job::State::Running, std::memory_order_acq_rel);
    for (;;) {
      job->Run();
      Job::State state = Job::State::Running;
      if (job->m_State.compare_exchange_strong(state, Job::State::Idle, std::memory_order_acq_rel,
                                               std::memory_order_acquire)) {
        return true;
      }
      // Posted while it ran, so the state is Job::State::Again.
      job->m_State.exchange(Job::State::Queued, std::memory_order_acq_rel);
      if (Push(*job)) {
        return true;
      }
      job->m_State.exchange(Job::State::Running, std::memory_order_acq_rel);
    }
  }

private:
  /** @brief One place of the queue. */
  struct Place {
    /// Whose turn the place is: its index plus `Places` times the laps done
    /// for a writer, one more than the writer's count for a reader; `0` until
    /// the constructor sets the index.
    std::atomic<std::size_t> sequence{0};
    /// The job a writer put there; `nullptr` at the start. Written before the
    /// sequence's release store and read after its acquire load.
    Job *job = nullptr;
  };

  /**
   * @brief A job's state after a post.
   * @param state Its state before: any.
   * @return `State::Queued` for an idle or queued job, `State::Again` for a
   *         running one or one already posted while it runs.
   */
  static constexpr Job::State Posted(Job::State state) {
    return state == Job::State::Running || state == Job::State::Again ? Job::State::Again : Job::State::Queued;
  }

  /**
   * @brief The place a count falls on.
   * @param count An enqueue or dequeue count, any.
   * @return Its place, `count` modulo `Places`.
   */
  Place &PlaceOf(std::size_t count) { return m_Places.at(count & (Places - 1)); }

  /**
   * @brief Puts a job at the back.
   *
   * A place a reader has taken the job from but not yet freed holds the
   * writer back until the reader frees it, a few instructions later, or an
   * interrupt's handler later on a core that takes interrupts. Only a queue
   * that holds `Places` jobs refuses.
   *
   * @param job The job, whose state is `State::Posting` on its first post or
   *        `State::Queued` on a requeue. Success sets `Queued` before the place
   *        becomes visible to a worker, so no state rollback can erase a post.
   * @return `true` once it is in; `false` if all places hold jobs.
   */
  bool Push(Job &job) {
#ifdef PRVSLY_WORK_QUEUE_TEST_HOOK
    if (test::WorkQueuePushHook != nullptr && !test::WorkQueuePushHook(job)) {
      return false;
    }
#endif
    std::size_t count = m_nEnqueued.load(std::memory_order_relaxed);
    for (;;) {
      Place &place = PlaceOf(count);
      const std::size_t sequence = place.sequence.load(std::memory_order_acquire);
      if (sequence == count) {
        if (m_nEnqueued.compare_exchange_weak(count, count + 1, std::memory_order_relaxed)) {
          place.job = &job;
          job.m_State.store(Job::State::Queued, std::memory_order_release);
          place.sequence.store(count + 1, std::memory_order_release);
          return true;
        }
        continue;
      }
      if (static_cast<std::ptrdiff_t>(sequence - count) < 0 && Held(count) >= static_cast<std::ptrdiff_t>(Places)) {
        return false;
      }
      count = m_nEnqueued.load(std::memory_order_relaxed);
    }
  }

  /**
   * @brief The jobs the queue holds, as a writer sees them.
   * @param enqueued The enqueue count the writer read, any.
   * @return @p enqueued less the dequeue count, from `0` to `Places`; below
   *         `0` if readers took more since the writer read @p enqueued.
   */
  std::ptrdiff_t Held(std::size_t enqueued) const {
    return static_cast<std::ptrdiff_t>(enqueued - m_nDequeued.load(std::memory_order_acquire));
  }

  /**
   * @brief Takes the job at the front.
   *
   * A place a writer has claimed but not yet filled reads as empty, though
   * jobs may follow it: the writer's post ends once it is filled, and the
   * board wakes the workers after every post.
   *
   * @return It, or `nullptr` if the queue is empty.
   */
  Job *Pop() {
    std::size_t count = m_nDequeued.load(std::memory_order_relaxed);
    for (;;) {
      Place &place = PlaceOf(count);
      const std::size_t sequence = place.sequence.load(std::memory_order_acquire);
      if (sequence == count + 1) {
        if (m_nDequeued.compare_exchange_weak(count, count + 1, std::memory_order_relaxed)) {
          Job *job = place.job;
          place.sequence.store(count + Places, std::memory_order_release);
          return job;
        }
      } else if (static_cast<std::ptrdiff_t>(sequence - (count + 1)) < 0) {
        return nullptr;
      } else {
        count = m_nDequeued.load(std::memory_order_relaxed);
      }
    }
  }

  /// The places, `Places` of them.
  std::array<Place, Places> m_Places{};
  /// The jobs put in so far, from `0` up, wrapping at the end of `std::size_t`; `0` at the start.
  std::atomic<std::size_t> m_nEnqueued{0};
  /// The jobs taken so far, likewise; `0` at the start. The queue is empty while it equals `m_nEnqueued`.
  std::atomic<std::size_t> m_nDequeued{0};
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_CONCURRENCY_WORK_QUEUE_HPP_
