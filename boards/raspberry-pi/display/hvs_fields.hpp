/**
 * @file hvs_fields.hpp
 * @brief The HVS fields and values the BCM2711 (HVS5) and the BCM2712
 *        (HVS6) share.
 *
 * A channel's control, display list memory, and the words of an RGB
 * plane's display list entry. What differs is in each board's `regs.hpp`.
 * Each board's `hvs_output.cpp` writes the channel's control, its
 * `list_entry.cpp` and `display_list.hpp` build the entry, and `ppf.cpp`
 * makes the PPF words.
 *
 * Source: the behaviour of the Linux vc4 display driver.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_HVS_FIELDS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_HVS_FIELDS_HPP_

#include "core/bits/bits.hpp"

#include <cstdint>

/** @brief The HVS's registers, fields and values. */
namespace kms::hvs {

/// The HVS's channels: `3`, each of whose running lists each board's `Hvs`
/// reads for the memory it uses.
constexpr unsigned ChannelCount = 3;

// A channel's control: width and height (less one on the HVS6).
/// Bit `31`: the channel runs. Each board's `Hvs` finds a running channel by
/// it, and sets it as it starts the channel again for a new mode.
constexpr std::uint32_t CtrlEnable = Bit(31);
/// Bit `30`: the channel is reset, as each board's `Hvs` stops it.
constexpr std::uint32_t CtrlReset = Bit(30);
/// Bits `28` to `16`: the channel's width in pixels, up to `8191`; less one
/// on the HVS6. The mode's width is read from it and written to it.
constexpr BitField CtrlWidth{28, 16};
/// Bits `12` to `0`: the channel's height in lines, up to `8191`; less one
/// on the HVS6.
constexpr BitField CtrlHeight{12, 0};

/// A channel's state, in each board's `StatMode`, when it is stopped: `0`.
/// Each board's `Hvs` refuses a channel in this state and no other, because a
/// running channel reads other states for moments: on a Pi 4 at 1920x1080,
/// `3` twice a frame for about 27,000 of 4,000,000 reads, `1` a few times,
/// and `2` otherwise (`ChannelRefusal()` in `pi4/channel_check.hpp`).
constexpr std::uint32_t ModeDisabled = 0;

/// A channel's frame count has 6 bits: `0x3F`, so it wraps after `63`. The
/// double buffering waits for the count after next with it
/// (`Frames::Reallocate` in `frames.hpp`).
constexpr unsigned FrameCountMask = (1U << 6U) - 1U;

/// Display list memory, from the HVS's base: `0x4000` bytes on.
/// `HvsChannel::ListWord()` finds a word there.
constexpr std::uint32_t DlistOffset = 0x4000;
/// Display list memory's words: `4096`. Each board's `Hvs` looks for the
/// firmware's lists in it to place the kernel's region clear of them.
constexpr unsigned DlistWords = 4096;

// Display list words: control 0. The size counts the entry's end word on
// the HVS6 only.
/// Bit `31`: the end of an entry, or of the list. A list of this word alone
/// shows the background (`HvsChannel::ShowBackground()`).
constexpr std::uint32_t CtlEnd = Bit(31);
/// Bit `30`: the entry is to be shown; every plane's control 0 has it.
constexpr std::uint32_t CtlValid = Bit(30);
/// Bits `29` to `24`: the entry's words, up to `63`.
constexpr BitField CtlSize{29, 24};
/// Bit `15`: not scaled, set for a plane shown at its own size
/// (`PlaneScaling::Control0()`).
constexpr std::uint32_t CtlUnity = Bit(15);
/// Bits `14` and `13`: the pixel's byte order.
constexpr BitField CtlOrder{14, 13};
/// Bits `10` to `8`: scaler channel 1's mode, the same as channel 0's here.
constexpr BitField CtlScl1{10, 8};
/// Bits `7` to `5`: scaler channel 0's mode: `SclPpfBoth`,
/// `SclPpfHorizontal` or `SclPpfVertical`, `0` when not scaled.
constexpr BitField CtlScl0{7, 5};
/// Bits `4` to `0`: the pixel format.
constexpr BitField CtlFormat{4, 0};
/// `CtlFormat`'s 32-bit RGBA: `7`, the one format the picture's plane has.
constexpr std::uint32_t FormatRgba8888 = 7;
/// `CtlOrder`'s `0xAARRGGBB` words: `2`, as the picture's pixels are
/// written.
constexpr std::uint32_t OrderArgb = 2;
/// The scaling mode with the PPF across and down: `0`.
constexpr std::uint32_t SclPpfBoth = 0;
/// The scaling mode with the PPF across only: `4`.
constexpr std::uint32_t SclPpfHorizontal = 4;
/// The scaling mode with the PPF down only: `5`.
constexpr std::uint32_t SclPpfVertical = 5;

// Control 2: fixed alpha, opaque.
/// Bits `31` and `30`: where alpha comes from.
constexpr BitField Ctl2AlphaMode{31, 30};
/// `Ctl2AlphaMode`'s fixed alpha, from `Ctl2Alpha`: `1`.
constexpr std::uint32_t AlphaModeFixed = 1;
/// Bits `15` to `4`: the fixed alpha, `0` to `0xFFF`.
constexpr BitField Ctl2Alpha{15, 4};
/// Opaque: `0xFFF`, the largest fixed alpha.
constexpr std::uint32_t AlphaOpaque = 0xFFF;
/// Control 2 for a plane that is opaque throughout: fixed alpha, `0xFFF`,
/// so the pixels' own alpha byte doesn't matter. The Pi 4's entry has it,
/// and the Pi 5's on its C stepping; the D stepping's differs
/// (`pi5/regs.hpp`).
constexpr std::uint32_t Ctl2FixedOpaque = Put(Ctl2AlphaMode, AlphaModeFixed) | Put(Ctl2Alpha, AlphaOpaque);

// Positions 1 and 2: the sizes on the screen and of the source.
/// Bits `12` to `0`: a size's width, up to `8191`.
constexpr BitField SizeW{12, 0};
/// Bits `28` to `16`: a size's height, up to `8191`.
constexpr BitField SizeH{28, 16};

/// A word the HVS writes itself as it works through the list: `0xC0C0C0C0`
/// where the kernel leaves room for it.
constexpr std::uint32_t Context = 0xC0C0C0C0;

// The PPF word.
/// Bit `31`: sharp, the nearest pixel; set for a plane scaled sharply.
constexpr std::uint32_t PpfNoInterpolation = Bit(31);
/// Bit `30`: `PPF_AGC`, set as Linux sets it, which has the hardware make up
/// a kernel whose taps fall short of one.
constexpr std::uint32_t PpfAgc = Bit(30);
/// Bits `24` to `8`: the step, source pixels a screen pixel in 16.16 fixed
/// point.
constexpr BitField PpfScale{24, 8};
/// Bits `6` to `0`: the initial phase, in `PhaseBits`' 1/64ths of a pixel,
/// signed.
constexpr BitField PpfPhase{6, 0};
/// The phase counts 1/64ths of a pixel: `6` bits of fraction.
/// `PpfWord()` shifts the step down to it.
constexpr unsigned PhaseBits = 6;
/// Bits `13` to `0`: a kernel word's kernel start, a word in display list
/// memory.
constexpr BitField KernelOffset{13, 0};
/// An entry names a kernel for the horizontal and vertical PPF of both
/// scaler channels: `4` words, each naming the same kernel.
constexpr unsigned KernelWordsPerEntry = 4;

/// A filter kernel's words in display list memory: `11`, 32 taps of 9 bits
/// three to a word with the centre twice and the rest mirrored
/// (`KernelWords()` in `scaler_kernels.hpp`).
constexpr unsigned KernelWords = 11;

}  // namespace kms::hvs

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_HVS_FIELDS_HPP_
