# core/concurrency: One core's turn at something, a queue from one core to another, and the queue of jobs the cores take work from.

MODULES += core/concurrency
core/concurrency.interface := core/concurrency/spsc_queue.hpp core/concurrency/turn.hpp core/concurrency/work_queue.hpp
core/concurrency.sources :=
core/concurrency.depends :=
core/concurrency.test_depends := core/testing
core/concurrency.tests := core/concurrency/spsc_queue_test core/concurrency/spsc_queue_threads_test core/concurrency/turn_test core/concurrency/work_queue_test core/concurrency/work_queue_threads_test
core/concurrency/spsc_queue_test.sources := core/concurrency/spsc_queue_test.cpp
core/concurrency/spsc_queue_threads_test.sources := core/concurrency/spsc_queue_threads_test.cpp
core/concurrency/spsc_queue_threads_test.sanitizers := thread
core/concurrency/turn_test.sources := core/concurrency/turn_test.cpp
core/concurrency/work_queue_test.sources := core/concurrency/work_queue_test.cpp
core/concurrency/work_queue_threads_test.sources := core/concurrency/work_queue_threads_test.cpp
core/concurrency/work_queue_threads_test.sanitizers := thread
