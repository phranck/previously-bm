/**
 * @file notification_layout.cpp
 * @brief Where the notifications over the NeXT's picture stand: see
 *        `notification_layout.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/notification_layout.hpp"

#include "prvsly_f12_layout.hpp"

namespace prvsly::f12 {

Box NotificationView() { return generated::kNotificationView; }

Box NotificationStackBox() { return generated::kNotificationStack; }

const NotificationLayout &NotificationLayoutOf(prvsly_notice notice) {
  switch (notice) {
    case PRVSLY_NOTICE_ADMIN:
      return generated::kNotificationAdmin;
    case PRVSLY_NOTICE_MISSING_DISK:
      return generated::kNotificationMissingDisk;
    default:
      return generated::kNotificationPrevious;
  }
}

const NotificationLayout &ClaimedAdminLayout() { return generated::kNotificationAdminClaimed; }

}  // namespace prvsly::f12
