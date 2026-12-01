/**
 * @file ddc.hpp
 * @brief Reading a display's EDID over a BCM2712 HDMI port's DDC bus.
 *
 * The firmware reads a display's EDID only when it starts. A display
 * plugged in later, which may be another or one the firmware never saw, is
 * read here, through the port's own I2C controller (a Broadcom BSC),
 * without the firmware. The mode setter asks for it before the firmware's
 * (`ModeSetter::ReadEdidOverDdc` in `mode_setting.cpp`).
 *
 * Each block is read in the transfers `PlanEdidBlockRead()` plans, polled,
 * with interrupts left to nobody. The steps of a transfer follow Linux.
 *
 * Sources:
 *  - Linux, `drivers/i2c/busses/i2c-brcmstb.c`: the registers, their
 *    fields, the 97.5 kHz setting, and the steps of
 *    `brcmstb_i2c_xfer_bsc_data()` and `brcmstb_send_i2c_cmd()`.
 *  - The BCM2712 device tree, `bcm2712.dtsi` (`ddc0`, `ddc1`): each port's
 *    controller and its `clock-frequency` of `97500`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_DDC_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_DDC_HPP_

#include "boards/raspberry-pi/display/register_address.hpp"
#include "core/hdmi/edid.hpp"

namespace kms {

/**
 * @brief Reads the EDID of the display on an HDMI port over its DDC bus.
 *
 * Holds the core while it reads: about `12` ms a block when the display
 * answers, and up to `100` ms a transfer if the bus hangs.
 *
 * @param controller The port's DDC controller (`Port::ddc` in `regs.hpp`).
 * @return The base block and as many extensions as it announces and the
 *         display gives, up to three, and what they say; `0` blocks and not
 *         valid if no display answers.
 */
DisplayEdid ReadDdcEdid(Mmio controller);

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_DDC_HPP_
