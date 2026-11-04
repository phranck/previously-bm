/**
 * @file start_check.hpp
 * @brief Whether the machine would start a kernel after a restart, which the frame asks before every restart or power-off it lets go ahead.
 *
 * On the Pi, the place `config.txt` names must hold a kernel, and after an
 * install the one with the digest that was sent (`CardKernelStore` in
 * `boards/raspberry-pi/admin/card_kernel_store.hpp`). A machine that would
 * not start is not restarted: its admin keeps answering, so the card can be
 * put right through it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_START_CHECK_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_START_CHECK_HPP_

namespace prvsly::admin {

/** @brief The question the frame asks before a restart. */
class StartCheck {
public:
  StartCheck() = default;
  StartCheck(const StartCheck &) = delete;
  StartCheck &operator=(const StartCheck &) = delete;
  StartCheck(StartCheck &&) = delete;
  StartCheck &operator=(StartCheck &&) = delete;
  virtual ~StartCheck() = default;

  /**
   * @brief Whether the kernel the machine would start next is there and whole.
   * @return `true` if it is; `false` otherwise, and then `Frame` refuses the restart with `kReasonKernelNotStartable`.
   */
  [[nodiscard]] virtual bool KernelStartable() = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_START_CHECK_HPP_
