# Raspberry Pi 5, Pi 500 and Pi 500+

Previously runs on the Pi 5 and the Pi 500 as a 64-bit kernel, `previously-pi5.img`. The Pi 500+ starts the same kernel, but has not run Previously yet. Wherever the hardware matches the Pi 4's, it runs the same code (`boards/raspberry-pi/` and `boards/raspberry-pi/display/`, see [raspberry-pi-4.md](raspberry-pi-4.md)). The emulator, the menus, USB keyboards and mice, Ethernet, Wi-Fi and the web UI work as on the Pi 4.

The Pi 5 keeps its firmware in its EEPROM. The card therefore adds only the Pi 5's device trees, `overlays/bcm2712d0.dtbo`, and the Wi-Fi firmware under the name Circle expects on the Pi 5, `firmware/brcmfmac43455-sdio.raspberrypi,5-model-b.*`.

## Picture

Previously shows the picture through the Pi 5's HVS with its own display driver (`boards/raspberry-pi/display/pi5/`), and sets the display's mode itself as on the Pi 4: the one *Resolution* in the Control Board's Display panel asks for, *Automatic* being the display's own preferred mode (see `video_driver` in [raspberry-pi-4.md](raspberry-pi-4.md)). The Pi 5's firmware ignores `hdmi_mode` and starts in a mode of its own choosing. `video_driver=firmware` uses the firmware's framebuffer instead, and it is the fall back if the driver can't take over.

The Pi 5 reads the display's EDID itself, over the HDMI port's DDC bus, and the log shows it as `EDID (HDMI0, DDC): ` followed by its blocks and modes. The firmware reads a display's EDID only as the Pi starts, so its copy is used only when the DDC bus gives nothing valid, and the log then shows it without `DDC`.

A Pi 5 started without a display gets no framebuffer from its firmware, and NeXTSTEP runs without a picture. When a display is plugged in, Previously starts that HDMI port itself, in the mode *Resolution* asks for if the display lists it, else in the display's preferred mode, else in 1080p at 60 Hz. The log then shows `HDMI0, HVS channel` with the channel and the size, as at a normal start. With `video_driver=firmware` the picture stays away until the Pi restarts.

A NeXTcube with its NeXTdimension switched on has two displays, the board's and the cube's own. With a display on each HDMI port, the Pi 5 shows the board's picture, with the Control Board, on one and the cube's own display on the other, and the log says `video: Second display on HDMI1` (or `HDMI0`). The picture with the Control Board stays on the display that shows it when the other display is plugged in, and the cube's display takes the other port. With one display plugged in, that display shows the board's picture on either port. The cube's display shows NeXTSTEP's grey until you switch it on in NeXTSTEP's Preferences, as [guide.md](guide.md) says under the NeXTdimension.

Every other NeXT has one display: every NeXTstation, and a NeXTcube without a NeXTdimension. Its picture, with the Control Board, goes to the port a display is plugged into and stays there. A display on the other port shows a black picture with two centered lines in its middle: "This NeXT has one display." and below it "Please use the other HDMI port." That holds for either port, for a display plugged in at the start and for one plugged in while NeXTSTEP runs, and the log says `video: Second display on HDMI1` (or `HDMI0`) for it as well.

The second display needs Previously's own display driver, so with `video_driver=firmware` the Pi 5 shows the NeXT's picture alone. The Pi 4 shows both displays the same way ([raspberry-pi-4.md](raspberry-pi-4.md)).

With `video_driver=firmware`, the Pi 5 shows the firmware's framebuffer, which `framebuffer_depth` in `config.txt` makes 32-bit. That framebuffer has only one page, so fast movement can tear.

## Sound

Sound goes to a USB sound device, and otherwise out over HDMI, on the port the display is plugged into (HDMI0 if both are), as `audio_out` in [raspberry-pi-4.md](raspberry-pi-4.md) says. A USB sound device plugged in or removed while NeXTSTEP runs switches the sound without a restart. The Pi 5 and Pi 500 have no headphone jack, so the sound stays on HDMI when its display goes, and the log says `HDMI0: the display is gone` (or `HDMI1`). Over HDMI the sound runs about 24 ms later than on the Pi 4, which keeps it clean on the Pi 5.

## Fan

The Active Cooler and the case fan, plugged into the fan connector of the Pi 5 or the Compute Module 5, run as the Control Board's Cooling panel sets them. *Hold Temperature*, the default, keeps the fan running and sets its speed so that the SoC stays at the target temperature, 55 °C by default. The fan never runs slower than 75 of 255 of its full speed (about 29 %), which is the lowest step Raspberry Pi OS uses, and speeds up smoothly the further and the longer the SoC is above the target. *On/Off* runs the fan at full speed from the switch-on temperature, 60 °C by default, and stops it at the switch-off temperature, 55 °C by default. Each temperature is set in steps of 5 °C, the target and the switch-on temperature from 40 to 80 °C and the switch-off temperature from 35 to 75 °C. The panel keeps the switch-off temperature below the switch-on temperature. Previously reads the temperature every 2 seconds, so a change in the panel takes effect within 2 seconds. The panel saves its choices as `fan`, `fan_target`, `fan_on_temp` and `fan_off_temp` in `previously.cfg` (see Options in [guide.md](guide.md)). A card that still says `fan=interval` switches as *On/Off* does, and one that says `fan=continuous` holds its `fan_on_temp`. The log says how fast the fan runs whenever its speed moves by 5 % of full speed or more and whenever the panel changes a setting, for example `Fan 41 % at 56.2 C, hold 55 C`. The Pi 500 has no fan connector, so it shows no Cooling panel and drives no fan.

`socmaxtemp` in `cmdline.txt` does not move the fan connector's temperature. `gpiofanpin` in `cmdline.txt` names a pin for a fan of Circle's own, on the Pi 4 as on the Pi 5. Circle switches that fan on while the SoC is hotter than `socmaxtemp`, 60 °C unless set, and off once it has cooled 5 °C below it. On the Pi 5, `gpiofanpin=45` changes nothing, because the fan connector's own control drives that pin.

## Shut Down

*Shut Down* asks the NeXT first by pressing its power key. The Control Board's Power Off recognizes NeXTSTEP's Power panel and answers Turn It Off. A keyboard's power key, a short press of the Pi 5's power button or the Pi 500's power key leaves that panel for you to answer. The ROM monitor's "really power down?" also needs your answer. Once NeXTSTEP has shut down and the NeXT has switched itself off, the Pi halts, so NeXTSTEP's disks stay clean. A NeXT that isn't switched off within two minutes leaves the Pi on. The power button or key starts the Pi again. Holding the power button down switches the Pi off at once, as the Pi 5 does without asking anything.
