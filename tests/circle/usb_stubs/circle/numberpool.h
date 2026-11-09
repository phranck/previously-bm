//
// numberpool.h
//
// Stands in for Circle's `CNumberPool` in the keyboard test, which gives each
// keyboard its device number (`lib/usb/usbkeyboard.cpp`).
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_PATCHES_USB_STUBS_NUMBERPOOL_H_
#define PRVSLY_PATCHES_USB_STUBS_NUMBERPOOL_H_

#include <circle/types.h>

/// @brief A pool of device numbers that always gives its smallest one.
class CNumberPool {
 public:
  /// @brief Makes the pool.
  /// @param nMin The smallest number it gives.
  explicit CNumberPool(unsigned nMin) : m_nMin(nMin) {}

  /// @brief Gives a number.
  /// @return The smallest number of the pool.
  unsigned AllocateNumber([[maybe_unused]] boolean bMustSucceed, [[maybe_unused]] const char *pFrom = nullptr) {
    return m_nMin;
  }

  /// @brief Takes a number back; the pool keeps no record.
  void FreeNumber([[maybe_unused]] unsigned nNumber) {}

 private:
  unsigned m_nMin = 0;  ///< The number the pool gives; set by the constructor.
};

#endif  // PRVSLY_PATCHES_USB_STUBS_NUMBERPOOL_H_
