# Raspberry Pi 4 B and Pi 400

Previously runs on the Pi 4 B as a 64-bit kernel, `previously-pi4.img`. The Pi 400 starts the same kernel, but has not run Previously yet.

The emulator draws the NeXT's picture in RGB565 (`boards/raspberry-pi/picture/video_output.cpp`), and converts the NeXT's 2-bit grays or 16-bit color as it copies the picture.

The kernel starts through Circle's ARM stub, `armstub8-rpi4.bin`. The emulator itself (`emulator/previous/`) and the Control Board (`interface/`) are the same on the Pi 4 and the Pi 5.

## Picture

Previously drives the Pi 4's display hardware itself (`boards/raspberry-pi/display/pi4/`). It takes over the HDMI port a display is plugged into, HDMI0 if both have one. It shows the NeXT's picture through the HVS, the Pi's hardware scaler, and it can set the display's mode itself. `video_driver` in `cmdline.txt` chooses how much of that it does:

| `video_driver` | What it does |
|---|---|
| `kms` (default) | As `hvs`, and also sets the video mode itself: the one *Resolution* asks for (the Control Board's Display panel, or `resolution` in `cmdline.txt`), at 60 Hz (the NeXT's own 68 Hz is unusual for a display). *Automatic* is the display's own preferred mode from its EDID, at its own rate. 1920x1080 and 1280x720 work when the display lists their 60 Hz modes, and 1024x768 when the EDID describes a 1024x768 mode among its detailed timings. A mode the Pi's HDMI can't run is refused, and the mode running stays. |
| `hvs` | Shows the picture through the HVS and leaves the mode as `config.txt` set it. A TV that goes dark for a while whenever the refresh rate changes works better with it. |
| `firmware` | Uses the firmware's framebuffer and scales the picture on the ARM. It is the choice when the other two cause trouble. |

When the driver meets a mode it does not know, or one of its steps fails, it falls back to the firmware's mode or to the firmware's framebuffer. The log, on the serial port or in `previously.log`, shows what happened, for example:

```text
kms: HDMI0, HVS channel 1, 1280x720
kms: EDID (HDMI0): 2 block(s), HDMI, 9 video modes, 2 detailed timing(s)
kms: EDID timing 1920x1080 at 60.00 Hz (148500 kHz, VIC 16), preferred
kms: EDID timing 1280x720 at 60.00 Hz (74250 kHz, VIC 4)
kms: Video mode 1920x1080 at 60.00 Hz (148500 kHz, VIC 16)
```

Where the driver can take over neither port, the warning names what stopped it for each port it tried:

```text
kms: Neither HDMI port is fed by the HVS (HDMI0: its HVS channel is stopped, HDMI1: its pixel valve is stopped); using the firmware's framebuffer
```

A display plugged in after the Pi has started, into either port, shows the picture a second later with `kms` and `hvs`. The log says `HDMI1: a display came` (or `HDMI0`), and `kms` then sets the display's mode as *Resolution* asks. This works because the card's `config.txt` has `hdmi_force_hotplug` for both ports, so the firmware runs both of them as if a display were plugged in. With `firmware` the picture stays on the port it started on.

A NeXTcube with its NeXTdimension switched on has two displays, the board's and the cube's own. With a display on each HDMI port, the Pi 4 shows the board's picture, with the Control Board, on one and the cube's own display on the other, and the log says `video: Second display on HDMI1` (or `HDMI0`). The picture with the Control Board stays on the display that shows it when the other display is plugged in, and the cube's display takes the other port. With one display plugged in, that display shows the board's picture on either port. The cube's display shows NeXTSTEP's grey until you switch it on in NeXTSTEP's Preferences, as [guide.md](guide.md) says under the NeXTdimension. Every other NeXT has one display, and a display on the other port then shows "This NeXT has one display." and "Please use the other HDMI port." The second display needs `kms` or `hvs`, so with `firmware` the Pi 4 shows the NeXT's picture alone. The two pictures share the HVS: each takes its own part of display list memory and of line buffer memory (`kms::PairedHvs` in `boards/raspberry-pi/display/paired_hvs.hpp`).

The picture is as large as the screen takes, with square pixels. Sharp pixels are scaled sharply by the HVS where the picture's height is a whole multiple of the NeXT's 832 lines, and smoothly at any other size.

The driver is written from what the Linux `vc4` driver and the BCM2711 device tree document about the hardware, and it holds no code of theirs.

## Sound

`audio_out` chooses where the sound goes:

- `auto` (the default): a USB sound device; else HDMI, on the port the display is plugged into (HDMI0 if both are); else the headphone jack if the display takes no sound. A Pi started without a display plays on the headphone jack.
- `usb`: a USB sound device, and nothing else. Without one the Pi plays no sound, and the log says so.
- `hdmi`.
- `headphones`: the Pi 4 B's 3.5 mm jack. The Pi 400 has none.

With `auto` and `usb` the sound follows a USB sound device while NeXTSTEP runs, without a restart. A device plugged in, on any socket, takes the sound over, and the log names it by its product name, as `<name> sound, 48000 Hz`. Once it is removed, the log says `<name> removed`, and `auto` goes back to HDMI, then the headphone jack, while `usb` plays nothing until a device is plugged in again. The device has to play 48000 Hz, and one that doesn't start is tried again once it is plugged in again. With `hdmi` and `headphones` a USB sound device changes nothing.

With `auto`, sound playing over HDMI moves to the headphone jack once the display has been gone for a second, and the log says `HDMI0: the display is gone` (or `HDMI1`) before it names the jack. A display unplugged, switched off or switched to another input counts as gone where it drops HDMI's hotplug signal. With `hdmi`, and on the Pi 400, which has no jack, the sound stays on HDMI and the log says only that the display is gone. When a display is plugged into either port, the sound goes back to HDMI on that port a second later and the log names it, as `HDMI1 sound, 48000 Hz`. With `auto` it stays on a USB sound device that plays, and with `headphones` on the Pi 4 B it stays on the jack.

## Shut Down

*Shut Down* asks the NeXT first by pressing its power key. The Control Board's Power Off recognizes NeXTSTEP's Power panel and answers Turn It Off. A keyboard's power key leaves that panel for you to answer. The ROM monitor's "really power down?" also needs your answer. Once NeXTSTEP has shut down and the NeXT has switched itself off, the Pi halts the way Linux powers it off, so NeXTSTEP's disks stay clean. A NeXT that isn't switched off within two minutes leaves the Pi on. The Pi 4 B halts; unplug it, or connect GPIO3 to ground, to start it again.
