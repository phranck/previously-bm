# Raspberry Pi 4 B and Pi 400

Previously runs on the Pi 4 B and Pi 400 as a 64-bit kernel,
`previously-pi4.img`. The emulator, menus, USB keyboards and mice,
networking and the web UI work as in the rest of the family.

Pi 4 support comes from [BMA800XL](https://github.com/aminch/bma800xl)
1.1.0, by way of [BMCoco](https://github.com/jhonnaker1/bmcoco).
BMA800XL's picture is 8-bit with a palette; BMCoco's and Previously's are
RGB565 (Previously converts the NeXT's 2-bit greys or 16-bit colour as it copies it), so the
display code (`boards/raspberry-pi/picture/video_output.cpp`) takes RGB565
instead. The rest is BMA800XL's.

The kernel starts through Circle's ARM stub, `armstub8-rpi4.bin`. The emulator itself (`emulator/previous/`) and the F12 menu (`interface/`) are the same on the Pi 4 and the Pi 5.

## Picture

BMA800XL has its own driver for the Pi 4's display hardware
(`boards/raspberry-pi/display/pi4/`). It takes over the HDMI port in use (HDMI0 if both are),
shows the NeXT's picture through the HVS, the Pi's hardware scaler, and can
set the display's mode itself. It is chosen with
`video_driver` in `cmdline.txt`:

| `video_driver` | What it does |
|---|---|
| `kms` (default) | As `hvs`, and also sets the video mode itself: the one *Resolution* asks for (the F12 menu's Display panel, or `resolution` in `cmdline.txt`), at 60 Hz (the NeXT's own 68 Hz is unusual for a display). *Automatic* is the display's own preferred mode from its EDID, at its own rate. 1920x1080 and 1280x720 work when the display lists their 60 Hz modes. A mode the Pi's HDMI can't run is refused, and the mode running stays. |
| `hvs` | Keeps the mode set in `config.txt`. Use it for a TV that goes blank for a while when the refresh rate changes. |
| `firmware` | The firmware's framebuffer, with the picture scaled by the ARM. Use it if the others give trouble. |

If something isn't as expected (an unknown mode, a step that doesn't
complete), the driver falls back to the firmware's mode or framebuffer.
The log (serial, or `previously.log`) shows what happened, for example:

```
kms: HDMI0, HVS channel 1, 1280x720
kms: EDID (HDMI0): 2 block(s), HDMI, 9 video modes, 2 detailed timing(s)
kms: EDID timing 1920x1080 at 60.00 Hz (148500 kHz, VIC 16), preferred
kms: EDID timing 1280x720 at 60.00 Hz (74250 kHz, VIC 4)
kms: Video mode 1920x1080 at 60.00 Hz (148500 kHz, VIC 16)
```

The picture is as large as the screen takes, with square pixels. Sharp pixels are scaled sharply by the HVS where the picture's height is a whole multiple of the NeXT's 832 lines, and smoothly at any other size.

The driver was written by examining the Linux `vc4` driver and the BCM2711
device tree, documenting the hardware's behaviour, and writing BMA800XL's
own code from that.

## Sound

`audio_out` chooses where the sound goes:

- `auto` (the default): a USB sound device; else HDMI, on the port the display is plugged into (HDMI0 if both are); else the headphone jack if the display takes no sound.
- `usb`: a USB sound device, and nothing else. Without one the Pi plays no sound, and the log says so.
- `hdmi`.
- `headphones`: the Pi 4 B's 3.5 mm jack. The Pi 400 has none.

With `auto` and `usb` the sound follows a USB sound device while NeXTSTEP runs, without a restart. A device plugged in, on any socket, takes the sound over, and the log names it by its product name, as `<name> sound, 48000 Hz`. Once it is removed, the log says `<name> removed`, and `auto` goes back to HDMI, then the headphone jack, while `usb` plays nothing until a device is plugged in again. The device has to play 48000 Hz, and one that doesn't start is tried again once it is plugged in again. With `hdmi` and `headphones` a USB sound device changes nothing.

## Shut Down

*Shut Down* asks the NeXT first by pressing its power key. The F12 menu's Power Off recognizes NeXTSTEP's Power panel and answers Turn It Off. A keyboard's power key, Fn+F10 on the Pi 400, leaves that panel for you to answer. The ROM monitor's "really power down?" also needs your answer. Once NeXTSTEP has shut down and the NeXT has switched itself off, the Pi halts the way Linux powers it off, so NeXTSTEP's disks stay clean. A NeXT that isn't switched off within two minutes leaves the Pi on. The Pi 400 switches itself off; Fn+F10 turns it back on. The Pi 4 B halts; unplug it, or connect GPIO3 to ground, to start it again.
