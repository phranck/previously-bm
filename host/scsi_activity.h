/**
 * @file scsi_activity.h
 * @brief The NeXT's SCSI disk activity, reported to the machine.
 *
 * This header is C, for Previous's C and the board's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_HOST_SCSI_ACTIVITY_H_
#define PRVSLY_HOST_SCSI_ACTIVITY_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Notes that the NeXT started reading or writing one SCSI disk sector.
 *
 * Previous calls this on the emulator's thread for each sector, whether the
 * backing image access later succeeds or fails. On the Pi the call only raises
 * the GPIO activity layer's atomic flag; core 0 turns that into a visible pulse
 * when `scsi_led_gpio` is configured. The desktop simulator does nothing.
 * Other SCSI commands and other card files report nothing here.
 */
void prvsly_scsi_activity(void);

#ifdef __cplusplus
}
#endif

#endif  /* PRVSLY_HOST_SCSI_ACTIVITY_H_ */
