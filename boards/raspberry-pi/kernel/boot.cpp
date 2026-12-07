/**
 * @file boot.cpp
 * @brief Where Circle hands the Pi to the kernel.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/kernel/pi_kernel.hpp"
#include "boards/raspberry-pi/log/log_device.hpp"

#include <circle/startup.h>

/**
 * @brief Starts the kernel and runs it; it ends only by restarting or
 *        switching off the Pi.
 *
 * A start that fails writes its log, with the line that says which step
 * failed, to the card before the cores halt (`FlushStartupLog()`), since
 * the start writes the log out only between its steps, and lets the serial
 * port send what it holds (`prvsly::Kernel::DrainSerial()`).
 *
 * @return Nothing once the kernel runs; `EXIT_HALT` if the start failed,
 *         after halting the cores.
 */
int main() {
  // The kernel is large: it lives outside the stack.
  static prvsly::Kernel kernel;
  if (!kernel.Start()) {
    FlushStartupLog();
    kernel.DrainSerial();
    halt();
    return EXIT_HALT;
  }
  kernel.Run();
}
