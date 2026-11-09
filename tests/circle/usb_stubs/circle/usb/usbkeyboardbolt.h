#ifndef CIRCLE_USB_USBKEYBOARDBOLT_H
#define CIRCLE_USB_USBKEYBOARDBOLT_H

#include <circle/types.h>

constexpr unsigned USBKEYB_REPORT_SIZE = 8;
constexpr u16 REPORT_PROTOCOL = 1;

class CUSBFunction {
};

class CUSBKeyboardDevice {
 public:
  explicit CUSBKeyboardDevice(CUSBFunction *) {}
  virtual ~CUSBKeyboardDevice() = default;

  virtual boolean Configure() { return TRUE; }
  virtual u16 GetHIDProtocol() const { return 0; }
  boolean ConfigureKeyboard(unsigned) { return TRUE; }
  virtual void ReportHandler(const u8 *, unsigned) {}
};

class CUSBKeyboardBoltDevice : public CUSBKeyboardDevice {
 public:
  explicit CUSBKeyboardBoltDevice(CUSBFunction *function);
  boolean Configure() override;
  u16 GetHIDProtocol() const override;
  void ReportHandler(const u8 *report, unsigned size) override;
};

#endif
