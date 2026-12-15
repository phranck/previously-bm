/**
 * @file mutex.h
 * @brief Host scheduler mutex for Circle's real mbed TLS threading adapter.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#pragma once

#include <mutex>

/** @brief The two scheduler operations used by CThreadingModule. */
class CMutex {
public:
  /** @brief Acquire the host mutex. */
  void Acquire() { m_Mutex.lock(); }
  /** @brief Release the host mutex. */
  void Release() { m_Mutex.unlock(); }

private:
  std::mutex m_Mutex;  ///< Host equivalent of the scheduler lock.
};
