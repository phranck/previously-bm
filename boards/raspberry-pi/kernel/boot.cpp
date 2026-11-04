/**
 * @file boot.cpp
 * @brief Where Circle hands the Pi to the kernel.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/kernel/pi_kernel.hpp"

#include <circle/startup.h>

/**
 * @brief Starts the kernel and runs it; it ends only by restarting or
 *        switching off the Pi.
 * @return Nothing once the kernel runs; `EXIT_HALT` if the start failed,
 *         after halting the cores.
 */
int main() {
  // The kernel is large: it lives outside the stack.
  static prvsly::Kernel kernel;
  if (!kernel.Start()) {
    halt();
    return EXIT_HALT;
  }
  kernel.Run();
}
