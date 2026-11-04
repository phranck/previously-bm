//
// synchronizationevent.h
//
// Stands in for Circle's `CSynchronizationEvent` in the TCP tests,
// `patches/circle/tcp_repeated_syn_test.cpp` and
// `patches/circle/tcp_reset_timer_test.cpp`. A TCP connection sets its
// events as its state changes (`lib/net/tcpconnection.cpp`) and waits on
// them only in the calls a socket makes, which the test does not make, so
// the event holds nothing but whether it is set.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TOOLS_PATCHES_SYNCHRONIZATIONEVENT_H_
#define PRVSLY_TOOLS_PATCHES_SYNCHRONIZATIONEVENT_H_

#include <circle/types.h>

/// @brief Circle's synchronization event, for one thread: it is set or not.
class CSynchronizationEvent {
 public:
  /// @brief Makes the event not set.
  /// @param state Whether it starts set: `FALSE` (the default, and Circle's)
  /// or `TRUE`.
  explicit CSynchronizationEvent(boolean state = FALSE) : m_State(state) {}

  /// @brief Makes the event not set.
  void Clear() { m_State = FALSE; }

  /// @brief Sets the event.
  void Set() { m_State = TRUE; }

  /// @brief Waits for the event; the test has one thread and nobody to set
  /// it meanwhile, so the call returns at once. The test calls no function of
  /// a connection that waits.
  void Wait() {}

  /// @brief Waits for the event or a time to pass; returns at once, as `Wait()`.
  /// @param microSeconds How long Circle would wait; unused.
  /// @return `TRUE`, which Circle's call returns when the time has passed.
  boolean WaitWithTimeout([[maybe_unused]] unsigned microSeconds) { return TRUE; }

  /// @brief Reads the event.
  /// @return `TRUE` when it is set, `FALSE` otherwise.
  boolean IsSet() const { return m_State; }

 private:
  /// Whether the event is set; default `FALSE`, set by the constructor.
  boolean m_State = FALSE;
};

#endif  // PRVSLY_TOOLS_PATCHES_SYNCHRONIZATIONEVENT_H_
