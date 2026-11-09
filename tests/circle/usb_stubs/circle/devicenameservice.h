//
// devicenameservice.h
//
// Stands in for Circle's `CDeviceNameService` in the keyboard test, where the
// keyboard driver registers itself as `ukbd<n>` (`lib/usb/usbkeyboard.cpp`).
// Nothing in the test looks a device up, so nothing is kept.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_PATCHES_USB_STUBS_DEVICENAMESERVICE_H_
#define PRVSLY_PATCHES_USB_STUBS_DEVICENAMESERVICE_H_

#include <circle/types.h>

/// @brief The device name service, which takes every registration and forgets it.
class CDeviceNameService {
 public:
  /// @brief The one service.
  /// @return The service every caller shares.
  static CDeviceNameService *Get() {
    static CDeviceNameService service;
    return &service;
  }

  /// @brief Takes a registration and forgets it.
  void AddDevice([[maybe_unused]] const char *pPrefix, [[maybe_unused]] unsigned nIndex,
                 [[maybe_unused]] void *pDevice, [[maybe_unused]] boolean bBlockDevice) {}

  /// @brief Takes a removal; nothing was kept.
  void RemoveDevice([[maybe_unused]] const char *pPrefix, [[maybe_unused]] unsigned nIndex,
                    [[maybe_unused]] boolean bBlockDevice) {}
};

#endif  // PRVSLY_PATCHES_USB_STUBS_DEVICENAMESERVICE_H_
