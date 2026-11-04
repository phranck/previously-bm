/**
 * @file hdmi_fields.hpp
 * @brief The fields and values both boards' HDMI blocks share.
 *
 * Only where the registers are differs between the BCM2711 and the
 * BCM2712 (each board's `regs.hpp`, as an `HdmiLayout`). The video side is
 * written by `hdmi.cpp` and `mode_setter.cpp` as a mode is set; the MAI and
 * the audio packet by the HDMI sound
 * (`boards/raspberry-pi/sound/hdmi_sound_device.cpp`).
 *
 * Source: the behaviour of the Linux vc4 display driver.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_HDMI_FIELDS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_HDMI_FIELDS_HPP_

#include "core/bits/bits.hpp"

#include <cstdint>

/** @brief An HDMI block's registers, fields and values. */
namespace kms::hdmi {

// VID_CTL, in the shared "hd" range at an offset per port. StartVideo()
// writes it with each mode; the boards' mode setters stop video with it.
constexpr std::uint32_t VidEnable = Bit(31);             ///< Bit `31`: video on.
constexpr std::uint32_t VidUnderflowEnable = Bit(30);    ///< Bit `30`: report a FIFO underflow.
constexpr std::uint32_t VidFrameCounterReset = Bit(29);  ///< Bit `29`: restart the frame counter.
/// Bit `28`: vertical sync active low, set for a mode whose vertical sync is
/// negative.
constexpr std::uint32_t VidVsyncLow = Bit(28);
/// Bit `27`: horizontal sync active low, set for a mode whose horizontal
/// sync is negative.
constexpr std::uint32_t VidHsyncLow = Bit(27);
/// Bit `23`: send black. Set with video on, and by the boards as video
/// stops.
constexpr std::uint32_t VidClearRgb = Bit(23);
/// Bit `18`: blank the picture. Set as a mode change stops video, cleared
/// once the new mode runs.
constexpr std::uint32_t VidBlankPixels = Bit(18);
constexpr std::uint32_t VidBlankInsert = Bit(16);        ///< Bit `16`: insert blanking.

// The core range.
/// `FIFO_CTL` bit `14`: the FIFO is recentred; `RecenterFifo()` waits up to
/// 10 ms for it.
constexpr std::uint32_t FifoRecenterDone = Bit(14);
/// `FIFO_CTL` bit `6`: recentre the FIFO, raised twice by `RecenterFifo()`.
constexpr std::uint32_t FifoRecenter = Bit(6);
/// `FIFO_CTL` bit `0`: the pixel valve leads; the mode setter writes it
/// alone before video starts.
constexpr std::uint32_t FifoMasterSlave = Bit(0);
/// `FIFO_CTL`'s bits software may write: `0xEFFF`, all but bit `12` of the
/// low 16. `RecenterFifo()` keeps these bits as they are.
constexpr std::uint32_t FifoWritable = 0xEFFF;
/// `RAM_PACKET_CONFIG` bit `16`: packets are sent. Without it the display
/// takes no sound (`Pi4HdmiSound::Start`); DVI clears it.
constexpr std::uint32_t RamPacketEnable = Bit(16);
/// `RAM_PACKET_CONFIG` bits `15` to `0`: one bit a packet slot, `0` to `15`.
constexpr BitField RamPacketSlots{15, 0};
/// `CRP_CFG` bit `24`: CTS comes from the CTS registers. The HDMI sound sets
/// it; until then `UpdateAudioClock()` writes no CTS.
constexpr std::uint32_t CrpExternalCts = Bit(24);
/// `CRP_CFG` bits `19` to `0`: the audio clock's N, up to `1048575`, which the
/// HDMI sound writes and `UpdateAudioClock()` reads.
constexpr BitField CrpN{19, 0};
/// `SCHEDULER_CONTROL` bit `15`: HDMI or DVI as set; the mode setter sets it
/// with each mode.
constexpr std::uint32_t SchedManualFormat = Bit(15);
/// `SCHEDULER_CONTROL` bit `5`: `IGNORE_VSYNC_PREDICTS`, set with each mode as
/// Linux sets it.
constexpr std::uint32_t SchedIgnoreVsyncPredicts = Bit(5);
/// `SCHEDULER_CONTROL` bit `1`: HDMI mode is running. `StartHdmiOrDvi()`
/// waits up to 1 s for it to follow `SchedHdmiMode`.
constexpr std::uint32_t SchedHdmiActive = Bit(1);
/// `SCHEDULER_CONTROL` bit `0`: HDMI rather than DVI; set for an HDMI sink,
/// cleared for a DVI one.
constexpr std::uint32_t SchedHdmiMode = Bit(0);
constexpr std::uint32_t HorzAVsyncPositive = Bit(15);  ///< `HORZA` bit `15`: vertical sync active high.
constexpr std::uint32_t HorzAHsyncPositive = Bit(14);  ///< `HORZA` bit `14`: horizontal sync active high.
constexpr BitField HorzAFront{28, 16};   ///< `HORZA` bits `28` to `16`: horizontal front porch.
constexpr BitField HorzAActive{13, 0};   ///< `HORZA` bits `13` to `0`: active pixels a line.
constexpr BitField HorzBBack{26, 16};    ///< `HORZB` bits `26` to `16`: horizontal back porch.
constexpr BitField HorzBSync{10, 0};     ///< `HORZB` bits `10` to `0`: horizontal sync.
constexpr BitField VertASync{28, 24};    ///< `VERTA0`, `VERTA1` bits `28` to `24`: vertical sync.
constexpr BitField VertAFront{22, 16};   ///< `VERTA0`, `VERTA1` bits `22` to `16`: vertical front porch.
constexpr BitField VertAActive{12, 0};   ///< `VERTA0`, `VERTA1` bits `12` to `0`: active lines.
/// `VERTB0`, `VERTB1` bits `29` to `16`: the vertical sync's offset: `0` in
/// `VERTB0`, half a line in `VERTB1`.
constexpr BitField VertBOffset{29, 16};
constexpr BitField VertBBack{8, 0};      ///< `VERTB0`, `VERTB1` bits `8` to `0`: vertical back porch.
/// `MISC_CONTROL` bits `3` to `0`: each pixel's repeats less one; written `0`,
/// no repetition.
constexpr BitField MiscPixelRepeat{3, 0};
/// `DEEP_COLOR_CONFIG_1` bits `10` to `8`: the pack phase.
constexpr BitField DeepColorPackPhase{10, 8};
constexpr std::uint32_t DeepColorPackPhaseDefault = 2;    ///< The pack phase Linux sets: `2`.
/// `DEEP_COLOR_CONFIG_1` bits `3` to `0`: colour depth.
constexpr BitField DeepColorDepth{3, 0};
constexpr std::uint32_t DeepColor8Bit = 0;                ///< 8 bits a colour: `0`, the one depth written.
constexpr std::uint32_t GcpEnable = Bit(31);              ///< `GCP_CONFIG` bit `31`: send the packet.
/// `GCP_WORD_1` bits `15` to `8`: colour depth, written `0`.
constexpr BitField GcpDepth{15, 8};
/// `GCP_WORD_1` bits `7` to `0`: the packet's first byte.
constexpr BitField GcpByte0{7, 0};
/// `GCP_WORD_1`'s first byte, bit `4`: sound and picture on.
constexpr std::uint32_t GcpClearAvMute = Bit(4);
/// `HOTPLUG` bit `0`: a display is plugged in. `DisplayPlugged()` reads it,
/// and the HDMI sound plays to the first port with it.
constexpr std::uint32_t HotplugConnected = Bit(0);

// The dvp range.
constexpr std::uint32_t ClockStop = 0x0BC;   ///< `CLOCK_STOP`, at `0x0BC`, written `0` as Linux writes it.
/// `VEC_INTERFACE_XBAR`'s value for RGB, `0x354021`, as Linux writes it
/// (`FeedRgb()`).
constexpr std::uint32_t XbarRgb = 0x354021;

// The csc range: control, then three rows of four 16-bit coefficients, two
// to a word, then the channel control.
constexpr std::uint32_t CscCtl = 0x00;           ///< The colour conversion's control, at `0x00`.
constexpr std::uint32_t CscEnable = Bit(2);      ///< `CscCtl` bit `2`: colour conversion on.
constexpr BitField CscMode{1, 0};                ///< `CscCtl` bits `1` and `0`: the conversion's mode.
constexpr std::uint32_t CscModeCustom = 3;       ///< `CscMode`'s rows as written: `3`.
/// The first row's first two coefficients, at `0x04`; `WriteCscRows()`
/// writes the rows from here.
constexpr std::uint32_t Csc12_11 = 0x04;
constexpr std::uint32_t CscRowBytes = 8;         ///< One row to the next: `8` bytes, two words.
constexpr std::uint32_t CscChannelCtl = 0x2C;    ///< The channel control, at `0x2C`, written `0`.

/// The packet RAM: one packet slot to the next, `0x24` bytes, nine words.
/// `WriteInfoFrame()` finds a slot by it.
constexpr std::uint32_t PacketStride = 0x24;

// The DVP block's MISC_CONFIG, the same on both boards ("brcm,brcm2711-dvp").
constexpr std::uint32_t DvpMiscConfig = 0x08;          ///< `MISC_CONFIG`, at `0x08` in the DVP block.
/// `MISC_CONFIG` bit `4`: HDMI1's 108 MHz audio clock gated off while set;
/// the HDMI sound clears it before HDMI1 plays.
constexpr std::uint32_t DvpHdmi1AudioClockOff = Bit(4);

// The MAI, from a port's MAI base in "hd". The HDMI sound writes all of it.
constexpr std::uint32_t MaiControl = 0x00;      ///< `MAI_CTL`, at `0x00`.
constexpr std::uint32_t MaiThreshold = 0x04;    ///< `MAI_THR`, at `0x04`.
constexpr std::uint32_t MaiFormat = 0x08;       ///< `MAI_FMT`, at `0x08`.
constexpr std::uint32_t MaiData = 0x0C;         ///< `MAI_DATA`, at `0x0C`, which the DMA writes the samples to.
constexpr std::uint32_t MaiSampleRate = 0x10;   ///< `MAI_SMP`, at `0x10`.

constexpr std::uint32_t MaiReset = Bit(0);          ///< `MAI_CTL` bit `0`: reset.
constexpr std::uint32_t MaiErrorFull = Bit(1);      ///< `MAI_CTL` bit `1`: the FIFO overflowed.
constexpr std::uint32_t MaiErrorEmpty = Bit(2);     ///< `MAI_CTL` bit `2`: the FIFO ran dry.
constexpr std::uint32_t MaiEnable = Bit(3);         ///< `MAI_CTL` bit `3`: enabled, as the sound starts.
/// `MAI_CTL`: the channel count, from bit `4`; `2` is written.
constexpr unsigned MaiChannelNumberShift = 4;
constexpr std::uint32_t MaiFlush = Bit(9);          ///< `MAI_CTL` bit `9`: flush the FIFO.
constexpr std::uint32_t MaiWholeSample = Bit(12);   ///< `MAI_CTL` bit `12`: whole samples.
constexpr std::uint32_t MaiChannelAlign = Bit(13);  ///< `MAI_CTL` bit `13`: channels aligned.
constexpr std::uint32_t MaiDelayed = Bit(15);       ///< `MAI_CTL` bit `15`: `DLATE`.

constexpr unsigned MaiThresholdDreqLowShift = 0;     ///< `MAI_THR`: DREQ low, from bit `0`.
constexpr unsigned MaiThresholdDreqHighShift = 8;    ///< `MAI_THR`: DREQ high, from bit `8`.
constexpr unsigned MaiThresholdPanicLowShift = 16;   ///< `MAI_THR`: panic low, from bit `16`.
constexpr unsigned MaiThresholdPanicHighShift = 24;  ///< `MAI_THR`: panic high, from bit `24`.
constexpr unsigned MaiThresholdDreqLowShiftD0 = 0;     ///< `MAI_THR` on the BCM2712's D0: DREQ low, from bit `0`.
constexpr unsigned MaiThresholdDreqHighShiftD0 = 7;    ///< ... DREQ high, from bit `7`.
constexpr unsigned MaiThresholdPanicLowShiftD0 = 15;   ///< ... panic low, from bit `15`.
constexpr unsigned MaiThresholdPanicHighShiftD0 = 23;  ///< ... panic high, from bit `23`.
constexpr std::uint32_t MaiThresholdDefault = 16;      ///< Every threshold, as Circle sets them: `16`.
constexpr std::uint32_t MaiThresholdPanicD0 = 0x10;    ///< The D0's panic thresholds, as Circle sets them: `0x10`.
constexpr std::uint32_t MaiThresholdDreqD0 = 0x1C;     ///< The D0's DREQ thresholds, as Circle sets them: `0x1C`.

constexpr unsigned MaiFormatSampleRateShift = 8;     ///< `MAI_FMT`: the sample rate's code, from bit `8`.
constexpr unsigned MaiFormatAudioFormatShift = 16;   ///< `MAI_FMT`: the audio format, from bit `16`.
constexpr std::uint32_t MaiFormatPcm = 2;            ///< The audio format PCM: `2`, the one written.

/// `MAI_SMP` bits `31` to `8`: N of the audio clock over the sample rate,
/// N/M, up to `16777215`.
constexpr BitField MaiSampleRateN{31, 8};
constexpr BitField MaiSampleRateM{7, 0};   ///< `MAI_SMP` bits `7` to `0`: M, less one, so M is `1` to `256`.

constexpr std::uint32_t MaiConfigTwoChannels = 0b11;    ///< `MAI_CONFIG`: the channel mask, two channels: `0b11`.
constexpr std::uint32_t MaiConfigBitReverse = Bit(26);  ///< `MAI_CONFIG` bit `26`: bit reverse.
constexpr std::uint32_t MaiConfigFormatReverse = Bit(27);  ///< `MAI_CONFIG` bit `27`: format reverse.
/// `MAI_CHANNEL_MAP`, as Circle sets it on the Pi 4 and 5: `0b00010000`.
constexpr std::uint32_t MaiChannelMapStereo = 0b00010000;

/// `AUDIO_PACKET_CONFIG`: the CEA mask, two channels: `0b11`.
constexpr std::uint32_t AudioPacketCeaTwoChannels = 0b11;
/// `AUDIO_PACKET_CONFIG`: the B frame's preamble, from bit `10`.
constexpr unsigned AudioPacketBFrameShift = 10;
/// `AUDIO_PACKET_CONFIG` bit `24`: zero data on inactive channels.
constexpr std::uint32_t AudioPacketZeroInactive = Bit(24);
/// `AUDIO_PACKET_CONFIG` bit `29`: zero data on sample flat.
constexpr std::uint32_t AudioPacketZeroOnSampleFlat = Bit(29);

// Firmware clock IDs: the HDMI state machine's (M2MC, the "hdmi" clock)
// and PIXEL_BVB, and the least the state machine runs at. RaiseHdmiClocks()
// asks for them.
constexpr std::uint32_t ClockHsm = 13;          ///< The HDMI state machine's clock: ID `13`.
constexpr std::uint32_t ClockBvb = 14;          ///< The BVB clock: ID `14`.
/// The state machine's slowest rate: `120000000` Hz, 120 MHz, below which
/// `RaiseHdmiClocks()` doesn't ask it to go.
constexpr std::uint32_t HsmMinHz = 120000000;

}  // namespace kms::hdmi

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_HDMI_FIELDS_HPP_
