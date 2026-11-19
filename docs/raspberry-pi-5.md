# Raspberry Pi 5, Pi 500 and Pi 500+

Previously runs on the Pi 5 and the Pi 500 as a 64-bit kernel, `previously-pi5.img`. The Pi 500+ starts the same kernel, but has not run Previously yet. Wherever the hardware matches the Pi 4's, it runs the same code (`boards/raspberry-pi/` and `boards/raspberry-pi/display/`, see [raspberry-pi-4.md](raspberry-pi-4.md)). The emulator, the menus, USB keyboards and mice, Ethernet, Wi-Fi and the web UI work as on the Pi 4.

The Pi 5 keeps its firmware in its EEPROM. The card therefore adds only the Pi 5's device trees, `overlays/bcm2712d0.dtbo`, and the Wi-Fi firmware under the name Circle expects on the Pi 5, `firmware/brcmfmac43455-sdio.raspberrypi,5-model-b.*`.

## Picture

Previously shows the picture through the Pi 5's HVS with its own display driver (`boards/raspberry-pi/display/pi5/`, from BMA800XL 1.3.0), and sets the display's mode itself as on the Pi 4: the one *Resolution* in the F12 menu's Display panel asks for, *Automatic* being the display's own preferred mode (see `video_driver` in [raspberry-pi-4.md](raspberry-pi-4.md)). The Pi 5's firmware ignores `hdmi_mode` and starts in a mode of its own choosing. `video_driver=firmware` uses the firmware's framebuffer instead, and it is the fall back if the driver can't take over.

With `video_driver=firmware`, the Pi 5 shows the firmware's framebuffer, which `framebuffer_depth` in `config.txt` makes 32-bit. That framebuffer has only one page, so fast movement can tear.

## Sound

Sound goes to a USB sound device, and otherwise out over HDMI, on the port the display is plugged into (HDMI0 if both are), as `audio_out` in [raspberry-pi-4.md](raspberry-pi-4.md) says. A USB sound device plugged in or removed while NeXTSTEP runs switches the sound without a restart. The Pi 5 and Pi 500 have no headphone jack. Over HDMI the sound runs about 24 ms later than on the Pi 4, which keeps it clean on the Pi 5.

## Fan

The Active Cooler and the case fan, plugged into the fan connector, run while the SoC is hotter than 60 °C and stop once it has cooled below 55 °C. Previously reads the temperature every 4 seconds. `socmaxtemp` in `cmdline.txt` moves the 60 °C to anything from 40 to 78, and the fan then stops 5 °C below that. Raspberry Pi OS sets the fan's speed in steps, while Previously only switches it on and off.

## Shut Down

*Shut Down* asks the NeXT first by pressing its power key. The F12 menu's Power Off recognizes NeXTSTEP's Power panel and answers Turn It Off. A keyboard's power key, a short press of the Pi 5's power button or the Pi 500's power key leaves that panel for you to answer. The ROM monitor's "really power down?" also needs your answer. Once NeXTSTEP has shut down and the NeXT has switched itself off, the Pi halts, so NeXTSTEP's disks stay clean. A NeXT that isn't switched off within two minutes leaves the Pi on. The power button or key starts the Pi again. Holding the power button down switches the Pi off at once, as the Pi 5 does without asking anything.
