/**
 * @file infoframe.hpp
 * @brief The InfoFrames the kernel sends, and how the HDMI packet RAM takes
 *        an InfoFrame.
 *
 * The AVI InfoFrame says what the picture is; the audio InfoFrame that
 * there is sound, in two channels, and that the rest is in the stream.
 *
 * Sources: CTA-861 (the InfoFrames' headers, payloads and checksums);
 * Circle, `lib/sound/hdmisoundbasedevice.cpp` (the audio InfoFrame as it
 * writes it).
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_HDMI_INFOFRAME_HPP_
#define PRVSLY_CORE_HDMI_INFOFRAME_HPP_

#include "core/hdmi/video_modes.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace kms {

/// The AVI InfoFrame's type, its header's first byte: `0x82`. It puts the
/// frame into packet RAM slot `2` (`PacketSlot()`), which `StartHdmiOrDvi`
/// in `boards/raspberry-pi/display/hdmi.cpp` leaves out of the packets it
/// carries over from before a mode change, so the frame is sent anew.
constexpr std::uint8_t kAviInfoFrameType = 0x82;
/// The audio InfoFrame's type: `0x84`. It puts the frame into packet RAM
/// slot `4`, which the HDMI sound stops as it resets
/// (`Pi4HdmiSound::ResetHdmi` in
/// `boards/raspberry-pi/sound/hdmi_sound_device.cpp`).
constexpr std::uint8_t kAudioInfoFrameType = 0x84;
/// The type of packet RAM slot `0`: `0x80`. An InfoFrame's slot is its type
/// less this (`PacketSlot()`).
constexpr std::uint8_t kInfoFrameTypeBase = 0x80;

/**
 * @brief An InfoFrame's slot in the packet RAM.
 *
 * `StopInfoFrame` and `WriteInfoFrame` in
 * `boards/raspberry-pi/display/hdmi.cpp` clear and set the slot's bit in
 * `RAM_PACKET_CONFIG`, wait for it in `RAM_PACKET_STATUS`, and write the
 * frame at the slot's place in the packet RAM.
 *
 * @param type The InfoFrame's type, from `0x80` to `0x8F` for the `16`
 *        slots; the kernel passes `kAviInfoFrameType` and
 *        `kAudioInfoFrameType`. A type outside that range names no slot.
 * @return The slot, from `0` to `15`: `2` for the AVI InfoFrame and `4` for
 *         the audio InfoFrame. It is also the slot's bit in
 *         `RAM_PACKET_CONFIG` and `RAM_PACKET_STATUS`.
 */
constexpr unsigned PacketSlot(std::uint8_t type) { return static_cast<unsigned>(type) - kInfoFrameTypeBase; }

/// An AVI InfoFrame's bytes: `17`, `3` of header, the checksum and `13` of
/// payload.
constexpr std::size_t kAviLength = 17;
/// An AVI InfoFrame, header first, `kAviLength` bytes.
using AviFrame = std::array<std::uint8_t, kAviLength>;

/**
 * @brief The AVI InfoFrame for a mode.
 *
 * `StartHdmiOrDvi` in `boards/raspberry-pi/display/hdmi.cpp` sends it to an
 * HDMI sink with each mode the mode setter sets.
 *
 * @param timing The mode. Its VIC, `0` or a known mode's, goes into the
 *        frame and decides its picture aspect.
 * @return The frame for RGB at limited range, the picture shown whole: 16:9
 *         for a VIC other than `0`, and no picture aspect for `0`.
 */
AviFrame AviInfoFrame(const Timing &timing);

/// An audio InfoFrame's bytes: `14`, `3` of header, the checksum and `10`
/// of payload.
constexpr std::size_t kAudioLength = 14;
/// An audio InfoFrame, header first, `kAudioLength` bytes.
using AudioFrame = std::array<std::uint8_t, kAudioLength>;

/**
 * @brief The audio InfoFrame for two-channel sound.
 *
 * The HDMI sound sends it as it starts (`Pi4HdmiSound::RunHdmi` in
 * `boards/raspberry-pi/sound/hdmi_sound_device.cpp`).
 *
 * @return The frame, everything but the channel count referring to the
 *         stream's own header.
 */
AudioFrame AudioInfoFrame();

/// The words of one packet in the HDMI packet RAM: `9`, the `36` bytes from
/// one slot's packet to the next (`hdmi::PacketStride` in
/// `boards/raspberry-pi/display/hdmi_fields.hpp`).
constexpr std::size_t kPacketWords = 9;
/// One packet as the packet RAM takes it, `kPacketWords` words.
using PacketWords = std::array<std::uint32_t, kPacketWords>;

/**
 * @brief An InfoFrame laid out as the HDMI packet RAM takes it.
 *
 * `WriteInfoFrame` in `boards/raspberry-pi/display/hdmi.cpp` writes the
 * words into the frame's slot, one after the other.
 *
 * @param frame The InfoFrame's bytes, header first, any number of them;
 *        past `28` bytes they are left out, and up to `28` the rest count
 *        as `0`.
 * @return `7` bytes in each of the first four pairs of words, `3` in the
 *         first word and `4` in the second, the first byte in the lowest
 *         bits; the last word `0`.
 */
PacketWords PacketRamWords(std::span<const std::uint8_t> frame);

}  // namespace kms

#endif  // PRVSLY_CORE_HDMI_INFOFRAME_HPP_
