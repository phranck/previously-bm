//
// synchronizationevent.h
//
// Stands in for Circle's `CSynchronizationEvent` in the TCP and socket tests,
// `tests/circle/tcp_*_test.cpp` and `tests/circle/socket_*_test.cpp`. A TCP
// connection sets its events as its state changes
// (`lib/net/tcpconnection.cpp`) and waits on them in the calls a socket makes,
// and a listening socket waits in `Accept()` on an event that the connections
// of its table set (`lib/net/socket.cpp`). The tests have one thread, so a
// wait cannot block: it runs what the test set as the other tasks
// (`SetWaitHook()`), such as the network task handing the connection the
// peer's next segment, until the event is set.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TOOLS_PATCHES_SYNCHRONIZATIONEVENT_H_
#define PRVSLY_TOOLS_PATCHES_SYNCHRONIZATIONEVENT_H_

#include <circle/types.h>

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <utility>

/// @brief Circle's synchronization event, for one thread: it is set or not, and a wait runs the test's other tasks.
class CSynchronizationEvent {
 public:
  /// @brief What runs while a task waits: the other tasks as the test plays them. Empty for none.
  using WaitHook = std::function<void()>;

  /// The waits after which a test counts as hung, counted from the start or from the last `SetWaitHook()`: `1000000`,
  /// far more than the few a test program makes, and reached within a moment by a call that waits in a loop until
  /// a state changes where neither the hook nor anything else changes it.
  static constexpr unsigned kMostWaits = 1000000;

  /// @brief Makes the event not set.
  /// @param state Whether it starts set: `FALSE` (the default, and Circle's)
  /// or `TRUE`.
  explicit CSynchronizationEvent(boolean state = FALSE) : m_State(state) {}

  /// @brief Makes the event not set.
  void Clear() { m_State = FALSE; }

  /// @brief Sets the event.
  void Set() { m_State = TRUE; }

  /// @brief Waits for the event: runs the hook the test set, the other tasks, until the event is set, and returns at
  /// once where it is set already, as Circle wakes a waiting task only with `Set()`. After `kMostWaits` waits it ends
  /// the test with a message, as a task that waits for good would hang it.
  void Wait() {
    while (m_State == FALSE) {
      RunOtherTasks();
    }
  }

  /// @brief Waits for the event or a time to pass: runs the hook as `Wait()` does.
  /// @param microSeconds How long Circle would wait; unused.
  /// @return `FALSE` when the event is set after the other tasks ran, `TRUE`, as Circle's call returns when the time
  /// has passed, when it is not.
  boolean WaitWithTimeout([[maybe_unused]] unsigned microSeconds) {
    RunOtherTasks();
    return m_State != FALSE ? FALSE : TRUE;
  }

  /// @brief Reads the event.
  /// @return `TRUE` when it is set, `FALSE` otherwise.
  boolean IsSet() const { return m_State; }

  /// @brief Sets what runs while a task waits, until the test sets another one or none.
  /// @param hook The other tasks; empty for none, which is the start.
  static void SetWaitHook(WaitHook hook) {
    Hook() = std::move(hook);
    Waits() = 0;
  }

 private:
  /// @brief Counts the wait, ends a test that waits for good, and runs the hook where there is one.
  static void RunOtherTasks() {
    if (++Waits() > kMostWaits) {
      std::fprintf(stderr, "a task waits for an event that nothing sets: the test would hang\n");
      std::abort();
    }
    if (Hook()) {
      Hook()();
    }
  }

  /// @brief The hook every event of the test runs while a task waits.
  /// @return The hook; empty at the start.
  static WaitHook &Hook() {
    static WaitHook hook;
    return hook;
  }

  /// @brief How many waits ran since the start or the last `SetWaitHook()`.
  /// @return The count; `0` at the start.
  static unsigned &Waits() {
    static unsigned waits = 0;
    return waits;
  }

  /// Whether the event is set; default `FALSE`, set by the constructor.
  boolean m_State = FALSE;
};

#endif  // PRVSLY_TOOLS_PATCHES_SYNCHRONIZATIONEVENT_H_
