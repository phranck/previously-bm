//
// usbhostcontroller.h
//
// Stands in for Circle's `CUSBHostController` in the keyboard test. The
// keyboard driver sends its LED status as a control message
// (`CUSBKeyboardDevice::SetLEDs()`), which the stand-in takes without a
// device behind it.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_PATCHES_USB_STUBS_USBHOSTCONTROLLER_H_
#define PRVSLY_PATCHES_USB_STUBS_USBHOSTCONTROLLER_H_

#include <circle/types.h>

/// @name The request fields of a control message, as Circle's `usb.h` defines them
/// @{
#define REQUEST_OUT 0           ///< Host to device.
#define REQUEST_CLASS 0x20      ///< A class request.
#define REQUEST_TO_INTERFACE 1  ///< Addressed to an interface.
/// @}

class CUSBEndpoint;

/// @brief The USB host controller, which takes every control message.
class CUSBHostController {
 public:
  /// @brief Sends a control message, here to nobody.
  /// @return `0`, success.
  int ControlMessage([[maybe_unused]] CUSBEndpoint *endpoint, [[maybe_unused]] u8 type, [[maybe_unused]] u8 request,
                     [[maybe_unused]] u16 value, [[maybe_unused]] u16 index, [[maybe_unused]] void *data,
                     [[maybe_unused]] u16 length) {
    return 0;
  }
};

#endif  // PRVSLY_PATCHES_USB_STUBS_USBHOSTCONTROLLER_H_
