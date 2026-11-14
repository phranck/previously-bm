# core/concurrency: One core's turn at something, queues between cores, one request at a time with what it carries, a record one core publishes and others read whole, a pointer one core swaps while another uses it, the jobs worker cores run, and the one function a core is given to run.

MODULES += core/concurrency
core/concurrency.interface := core/concurrency/core_task.hpp core/concurrency/handoff.hpp core/concurrency/kept.hpp core/concurrency/mailbox.hpp core/concurrency/seqlock.hpp core/concurrency/spsc_queue.hpp core/concurrency/turn.hpp core/concurrency/work_queue.hpp
core/concurrency.sources :=
core/concurrency.depends :=
core/concurrency.test_depends := core/testing
core/concurrency.tests := core/concurrency/core_task_threads_test core/concurrency/handoff_test core/concurrency/handoff_threads_test core/concurrency/kept_test core/concurrency/mailbox_test core/concurrency/mailbox_threads_test core/concurrency/seqlock_test core/concurrency/seqlock_threads_test core/concurrency/spsc_queue_test core/concurrency/spsc_queue_threads_test core/concurrency/turn_test core/concurrency/work_queue_test core/concurrency/work_queue_threads_test
core/concurrency/core_task_threads_test.sources := core/concurrency/core_task_threads_test.cpp
core/concurrency/core_task_threads_test.sanitizers := thread
core/concurrency/handoff_test.sources := core/concurrency/handoff_test.cpp
core/concurrency/handoff_threads_test.sources := core/concurrency/handoff_threads_test.cpp
core/concurrency/kept_test.sources := core/concurrency/kept_test.cpp
core/concurrency/handoff_threads_test.sanitizers := thread
core/concurrency/mailbox_test.sources := core/concurrency/mailbox_test.cpp
core/concurrency/mailbox_threads_test.sources := core/concurrency/mailbox_threads_test.cpp
core/concurrency/mailbox_threads_test.sanitizers := thread
core/concurrency/seqlock_test.sources := core/concurrency/seqlock_test.cpp
core/concurrency/seqlock_threads_test.sources := core/concurrency/seqlock_threads_test.cpp
core/concurrency/seqlock_threads_test.sanitizers := thread
core/concurrency/spsc_queue_test.sources := core/concurrency/spsc_queue_test.cpp
core/concurrency/spsc_queue_threads_test.sources := core/concurrency/spsc_queue_threads_test.cpp
core/concurrency/spsc_queue_threads_test.sanitizers := thread
core/concurrency/turn_test.sources := core/concurrency/turn_test.cpp
core/concurrency/work_queue_test.sources := core/concurrency/work_queue_test.cpp
core/concurrency/work_queue_test.flags := -DPRVSLY_WORK_QUEUE_TEST_HOOK
core/concurrency/work_queue_threads_test.sources := core/concurrency/work_queue_threads_test.cpp
core/concurrency/work_queue_threads_test.sanitizers := thread
