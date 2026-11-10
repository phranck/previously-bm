//
// usbhiddevice.h
//
// Stands in for Circle's `CUSBHIDDevice` and the USB function below it in the
// keyboard test, `tests/circle/usb_bolt_rollover_test.cpp`. The keyboard
// drivers (`lib/usb/usbkeyboard.cpp`, `lib/usb/usbkeyboardbolt.cpp`,
// `lib/usb/usbkeyboard8bitdo.cpp`) only receive reports through
// `ReportHandler()`, which the test calls itself, so nothing here talks to a
// USB host.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_PATCHES_USB_STUBS_USBHIDDEVICE_H_
#define PRVSLY_PATCHES_USB_STUBS_USBHIDDEVICE_H_

#include <circle/usb/usbhostcontroller.h>
#include <circle/types.h>

/// @brief A USB device descriptor, with the two fields the keyboard driver reads.
struct TUSBDeviceDescriptor {
  u16 idVendor = 0;   ///< The vendor ID; `0`, no vendor the driver treats specially.
  u16 idProduct = 0;  ///< The product ID; `0`, no product the driver treats specially.
};

/// @brief A descriptor of an interface; the stand-in function has none.
struct TUSBDescriptor {};

/// @brief A USB device, which only hands out its descriptor.
class CUSBDevice {
 public:
  /// @brief The device descriptor.
  /// @return A descriptor of IDs `0`.
  const TUSBDeviceDescriptor *GetDeviceDescriptor() const { return &m_Descriptor; }

 private:
  TUSBDeviceDescriptor m_Descriptor;  ///< The descriptor; IDs `0` by default.
};

/// @brief A USB endpoint; the stand-in never transfers anything on it.
class CUSBEndpoint {};

/// @brief A USB function, as far as the keyboard driver calls it.
class CUSBFunction {
 public:
  CUSBFunction() = default;
  virtual ~CUSBFunction() = default;

  /// @brief Configures the function; overridden by the driver.
  /// @return `TRUE`.
  virtual boolean Configure() { return TRUE; }

  /// @brief The device of the function.
  /// @return A device with IDs `0`.
  CUSBDevice *GetDevice() const { return &s_Device; }

  /// @brief The default endpoint.
  /// @return The one stand-in endpoint.
  CUSBEndpoint *GetEndpoint0() const { return &s_Endpoint; }

  /// @brief The host controller.
  /// @return The stand-in controller, which takes every control message.
  CUSBHostController *GetHost() const { return &s_Host; }

  /// @brief A sub descriptor of the interface.
  /// @param type The descriptor type; unused.
  /// @return `nullptr`, none.
  const TUSBDescriptor *GetDescriptor([[maybe_unused]] u8 type) { return nullptr; }

  /// @brief The interface number.
  /// @return `0`.
  u8 GetInterfaceNumber() const { return 0; }

 private:
  static inline CUSBDevice s_Device;              ///< The one device.
  static inline CUSBEndpoint s_Endpoint;          ///< The one endpoint.
  static inline CUSBHostController s_Host;        ///< The one host controller.
};

/// @brief A USB HID device, as far as the keyboard driver calls it.
class CUSBHIDDevice : public CUSBFunction {
 public:
  /// @brief Makes the device.
  /// @param function The function it was found as; unused.
  explicit CUSBHIDDevice([[maybe_unused]] CUSBFunction *function) {}

  /// @brief Configures the HID side.
  /// @param size The largest report; unused.
  /// @return `TRUE`.
  boolean ConfigureHID([[maybe_unused]] unsigned size) { return TRUE; }

 protected:
  /// @brief The HID protocol of the device.
  /// @return `0`, the boot protocol.
  virtual u16 GetHIDProtocol() const { return 0; }

  /// @brief Starts reading reports; the test hands them over itself.
  /// @return `TRUE`.
  boolean StartRequest() { return TRUE; }

  /// @brief Takes a report, as the driver does.
  /// @param report The report, or `nullptr` on failure.
  /// @param size Its bytes.
  virtual void ReportHandler(const u8 *report, unsigned size) = 0;
};

#endif  // PRVSLY_PATCHES_USB_STUBS_USBHIDDEVICE_H_
