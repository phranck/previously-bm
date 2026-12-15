/**
 * @file trial_startup.hpp
 * @brief Coordinate the kernel and the listening admin on Circle's cooperative core 0.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */
#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_TRIAL_STARTUP_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_TRIAL_STARTUP_HPP_

#include "interface/admin-update/boot_trial.hpp"

namespace prvsly {

/** @brief Keep the guest out of its ROM until the admin has decided a managed trial. */
class TrialStartup {
public:
  /** @brief Tell the listener all kernel startup steps succeeded.
   * @param managed Whether the bootloader started our one-shot selector. */
  void Ready(bool managed) { m_State = managed ? State::Waiting : State::Launch; }

  /** @brief Check whether the listener must still yield. @return True until the kernel reaches the guest launch point. */
  [[nodiscard]] bool Starting() const { return m_State == State::Starting; }

  /** @brief Reserve the decision for the bound listener. @return True for an active trial. */
  [[nodiscard]] bool BeginCheck() {
    if (m_State != State::Waiting) {
      return false;
    }
    m_State = State::Checking;
    return true;
  }

  /** @brief Publish the actual selector outcome to the kernel.
   * @param result Result of the full confirmation after listener binding. */
  void Finish(admin::TrialResult result) {
    // When restoration failed the card needs repair. Keep the system up for recovery.
    if (m_State == State::Checking) {
      m_State = result == admin::TrialResult::Promoted || result == admin::TrialResult::Repair ? State::Launch : State::Restart;
    }
  }

  /** @brief Check the guest launch barrier, never abandoning a selector write.
   * @param expired Whether the network and listener startup deadline passed.
   * @return True while the kernel must keep scheduling Circle tasks. */
  [[nodiscard]] bool Waiting(bool expired) {
    if (expired && m_State == State::Waiting) {
      m_State = State::Restart;
    }
    return m_State == State::Waiting || m_State == State::Checking;
  }

  /** @brief Check the final decision. @return True if the guest may start. */
  [[nodiscard]] bool Launch() const { return m_State == State::Launch; }

private:
  /// The single boot's progress on core 0.
  enum class State {
    Starting,  ///< Kernel initialization is incomplete.
    Waiting,   ///< Await the network and the admin listener.
    Checking,  ///< The listener is verifying or writing the selector.
    Launch,    ///< Ordinary start, promotion or recovery with power retained.
    Restart,   ///< Return to the previous boot set without opening guest media.
  };
  State m_State = State::Starting;  ///< Only the startup and listener tasks access this.
};

}  // namespace prvsly
#endif
