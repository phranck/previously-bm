# Previously User Guide

Previously turns a Raspberry Pi 4 or 5 into a NeXT: the NeXT Computer (the 68030 Cube), the NeXTcube, the NeXTstation and their Turbo and Color models. It runs the Previous emulator directly on the hardware, so the NeXT starts within seconds of switching the Pi on.

Previously is new. It is tested on a Raspberry Pi 4 B, a Pi 5 and a Pi 500, and in the desktop simulator. A Pi 400 or a Pi 500+ starts the same kernels, but neither has run Previously yet. How fast NeXTSTEP runs on each Pi is under [Speed on the Pis](#speed-on-the-pis).

## The SD card

| File or folder   | What it is                                                  |
|------------------|-------------------------------------------------------------|
| `previously-pi4.img`, `previously-pi5.img` | Previously for the Pi 4 and Pi 400, and the Pi 5, 500 and 500+ |
| `start4.elf`, `fixup4.dat`, `armstub8-rpi4.bin`, `*.dtb`, `overlays/` | Raspberry Pi firmware (the Pi 5's own is in its EEPROM) |
| `README.txt`, `guide.md` | A short introduction, and this guide              |
| `config.txt`     | Raspberry Pi firmware settings: the display mode            |
| `cmdline.txt`    | Previously's options (see Options)                              |
| `previously.cfg`     | Settings changed in the F12 menu (written by Previously)    |
| `previously.password` | The admin password's salted scrypt hash, never the password itself (written by the admin, also for the F12 menu's Set Password...) |
| `previous.cfg`   | Previous's settings: the machine, ROMs, memory, the disks (written when the F12 menu changes them, and by a start that finds none or has to change one) |
| `roms/`          | Your system ROMs and the included NeXTdimension ROM (see ROMs) |
| `disks/`         | For your disk images (any folder works)                     |
| `Documents/Pictures/` | Pictures of the NeXT's screen taken in the HTTP admin, as `Screen YYYY-MM-DD HH.MM.SS.png` in the Pi's local time (written by Previously) |
| `firmware/`      | Wi-Fi firmware                                              |
| `LICENSE.txt`, `licenses/` | Previously's license, and the licenses of the software it holds |

The NeXT writes straight to its disk images on the card, and Previously pushes what it wrote out to the card two seconds after the NeXT stopped writing, and at the latest five seconds after the first write that waits while it keeps writing. Shutting NeXTSTEP down first keeps its disk tidy. The F12 menu's Power Off presses the NeXT's power key, answers NeXTSTEP's Power panel with Turn It Off, and switches the Pi off once the NeXT has switched itself off. The NeXT's F10 power key and the Pi 5's power button leave the Power panel for you to answer. Switching the Pi off without shutting NeXTSTEP down leaves its disk marked as not shut down, and the next start checks the whole file system, as on a real NeXT.

### Starting from a USB stick or SSD

A Pi 4, 400, 5 or 500 also starts Previously from a USB stick or a USB SSD. Format the drive with one FAT32 partition and copy the card's files onto it, exactly as onto an SD card. The Pi's bootloader starts only from a FAT partition that holds `start4.elf` on a Pi 4 or `config.txt` on a Pi 5 ([autoboot.txt](https://github.com/raspberrypi/documentation/blob/master/documentation/asciidoc/computers/config_txt/autoboot.adoc)), and the card's files have both. Previously then keeps its settings, disk images and log on that drive.

Plug in only the one drive Previously is on. With several drives the bootloader starts from whichever answers first ([USB mass storage boot](https://github.com/raspberrypi/documentation/blob/master/documentation/asciidoc/computers/raspberry-pi/boot-msd.adoc)), and Previously takes the first USB drive it finds, which may be another one.

Previously looks for its files on the medium the Pi started from. After a start from USB it uses the USB drive. Otherwise it uses the SD card, and the USB drive when there is no SD card.

**Pi 4 and Pi 400.** Remove the SD card, and the Pi starts from the USB drive. Its bootloader's default order, `BOOT_ORDER=0xf41`, tries the SD card first and USB after it ([BOOT_ORDER](https://github.com/raspberrypi/documentation/blob/master/documentation/asciidoc/computers/raspberry-pi/eeprom-bootloader.adoc)). A Pi 4 from the first production runs may need a bootloader update first ([USB mass storage boot](https://github.com/raspberrypi/documentation/blob/master/documentation/asciidoc/computers/raspberry-pi/boot-msd.adoc)). To start from USB while an SD card is in the slot, set `BOOT_ORDER=0xf14`, which tries USB first, from Raspberry Pi OS with `sudo rpi-eeprom-config --edit` and a restart ([Bootloader configuration](https://github.com/raspberrypi/documentation/blob/master/documentation/asciidoc/computers/raspberry-pi/eeprom-bootloader.adoc)).

**Pi 5 and Pi 500.** Remove the SD card as well. Without a bootable SD card the bootloader tries NVMe and then USB ([Boot Order](https://github.com/raspberrypi/documentation/blob/master/documentation/asciidoc/computers/configuration/firmware.adoc)). On a 3 A power supply the Pi 5 does not start from USB by itself. Either put `usb_max_current_enable=1` into the drive's `config.txt`, or press the power button once after the USB start failed, which lets this one start go on ([Boot flow](https://github.com/raspberrypi/documentation/blob/master/documentation/asciidoc/computers/raspberry-pi/bootflow-eeprom.adoc)). A supply that reports 5 A needs neither, because the Pi then raises the USB current limit by itself ([Firmware parameters](https://github.com/raspberrypi/documentation/blob/master/documentation/asciidoc/computers/configuration/reference.adoc)).

## ROMs

A NeXT starts from its ROM. The NeXT's system ROMs are copyrighted and not included: copy images of yours into the card's `roms` folder, whose `README.txt` says which ROM fits which NeXT ([card/roms.txt](../card/roms.txt) in the source). Previously finds them by size: 64K for the NeXT Computer (ROM 0.8 to 1.2), 128K for the 68040 machines (ROM 2.x) and the Turbos (ROM 3.x, told by a name with "3." in it, as `Rev_3.3_v74.BIN`). The NeXTdimension ROM is included from [Previous 4.5 (r1858)](https://previous.nextcommunity.net/release/Previous_4.5-macOS-r1858.zip) as `ND_step1_v43.BIN`. The web admin shows its source, size and SHA-256, installs it in the card's `roms` folder if it is missing, and offers it for download. Another ROM can be chosen in the F12 menu's Machine panel: *Choose ROM...* lists the ROMs in the card's `roms` folder that start the machine the panel has chosen, each with the machines it starts, and *Choose* takes the one chosen for that machine. With a NeXTdimension enabled, its own *Choose ROM...* lists only the board's ROMs.

Without a hard disk in SCSI Disk 0, the NeXT on a new card stays in its ROM monitor at the `NeXT>` prompt, where `help` lists the monitor's commands. As soon as SCSI Disk 0 holds a hard disk (see Disks), the NeXT starts from it.

## Disks

The F12 menu's *Disks* panel lists the NeXT's drives, and the group beside the list shows the drive chosen: the disk in it, and what it is.

- **SCSI Disk 0 to 6**: each a hard disk, a CD-ROM or a floppy drive, or none, as its radio buttons choose, with a disk image. NeXTSTEP and OPENSTEP are installed on a hard disk image (a raw image of the whole disk). On the Pi an image can be as large as a file on the card's FAT32, which is 4 GiB less one byte. The NeXT sees such an image with its whole size and reads and writes it beyond 2 GiB at the right place, on a Pi 4 as on a Pi 5 ([#157](https://github.com/phranck/previously-bm/issues/157)). A hard disk put into SCSI Disk 0 of a NeXT that starts from its ROM monitor also makes it start from that disk (the Startup panel's *Start From* chooses otherwise).
- **Optical Drive 0, 1**: the NeXT Computer's magneto-optical drives, with optical disk images, each connected or not (*Drive Connected*).
- **Floppy Drive**: the 2.88 MB floppy drive of the 68040 machines, connected or not.

*Insert Disk...* browses the card's folders as NeXTSTEP's Open panel does, in the `disks` folder at first and later in the folder last used, and *Insert* puts the image chosen into the drive. It offers the files whose names end in a disk image's extension: `.dd`, `.dsk`, `.hd`, `.img`, `.raw` or `.sd` for a hard disk, `.cdr` or `.iso` for a CD-ROM, `.od` for an optical disk and `.fd` for a floppy. *Eject* takes the disk out, after asking. *Write Protected* protects the disk in the drive. It is not offered for the hard disk the NeXT starts from, as NeXTSTEP's disk check stalls on a write protected start disk; a protection already set can still be taken away there.

The menu writes the drives back as it closes. Changing a hard disk, a SCSI target's kind or a drive's connection restarts the NeXT, and a CD-ROM, an optical disk or a floppy goes in at once.

**Blank disks**: *New Blank Disk...*, for a SCSI target or the floppy drive, lists the sizes of the NeXT's own drives, which Previous recognizes: 105 MB to 2.8 GB hard disks, two of them for NeXTSTEP before 2.0, and 720 KB, 1.44 MB and 2.88 MB floppies. *Create* writes an empty disk image of that size into the card's `disks` folder and puts it into the drive, for installing NeXTSTEP on (from a CD-ROM image in another SCSI target) or for more space. NeXTSTEP's BuildDisk (or Disk.app) then labels and formats it. A big one takes a while to write to the SD card; the panel shows how far it is.

## SCSI activity LED

An external LED can show when the emulated NeXT reads or writes its SCSI disk images. Set `scsi_led_gpio=18` in `cmdline.txt` or `previously.cfg` to use BCM GPIO18, for example. The number is the BCM GPIO number, not the physical pin number on the header. Any BCM GPIO from 0 to 27 is accepted except 14 and 15, which belong to the serial port, and the fan's pin where `gpiofanpin` in `cmdline.txt` names one. Without the setting or with a negative value, no pin is used. A pin that is not accepted is not used either, and the log says so. A change takes effect after Previously restarts.

Each sector read or write turns the LED on for 30 ms. Another access during that time extends the pulse, so sustained activity keeps the LED on. Other SCSI commands and accesses to unrelated card files do not light it.

The GPIO uses 3.3 V logic. Connect the GPIO through a 1 kΩ series resistor to the LED's anode, and connect the LED's cathode to ground. Do not connect an LED without a series resistor. Check that no attached HAT or other hardware uses the chosen pin.

## The F12 menu

**F12** opens the F12 menu, in NeXTSTEP's look, and the NeXT stops while it's open. Its picture is always sharp, because the screen shows it at a whole scale: once on a screen of fewer than 1200 rows, twice from 1200 rows, three times from 1800. At that scale it fills the screen up to 1120 by 832, so it is 1024 by 600 on a screen of 1024 by 600 and 1120 by 832 on one of 1920 by 1080. It stands in the middle, with the desk's purple around it. The menu is at its upper left, each entry's panel opens beside it, and a question stands in the middle. It opens as it was left: the panels open when it closed open again, the one that was in front still in front, and without one no entry is lit.

The keyboard reaches everything. The up and down arrows light an entry, and **Return** opens its panel or asks its question. In a panel, **Tab** walks the controls (**Shift-Tab** walks back), the arrow keys move a choice, a slider or a list, **Space** turns a switch over or presses a button, and what is typed goes into an entry. **Esc** closes a question, or else the panel the keys are in, and in the menu it closes the menu. **F10** takes the keys from the panel in front to the menu and back. **F12** closes the menu wherever it is. The mouse works too: NeXTSTEP's arrow follows it, a click picks what it lands on, and a slider can be dragged.

Several panels can be open at once, and they may overlap. The one in front is the key window, the one the keyboard works in: its title bar is black, the others' are dark gray, and the menu lights its entry. A click on an entry opens its panel in front, or brings it to the front where it is already open. A click into a panel behind brings it to the front, and that first click does nothing else, as in NeXTSTEP. A panel's close button at the right of its title bar closes it, as **Esc** closes the one in front, and the panel behind it is then the key window. While a panel is open, the keys work in it. **F10** takes them to the menu, its entry still lit and the panel's title bar dark gray. There the up and down arrows light another entry, and **Return**, the right arrow or **Space** opens its panel in front or brings it to the front. **F10** in the menu gives the keys back to the panel in front, to the control they were on. With no panel open, F10 does nothing. A panel moves when its title bar is dragged, and it stays inside the picture. It opens again where it was left, also after a restart, and where that place no longer fits the picture, it opens beside the menu.

| Entry              | What it has |
|--------------------|-------------|
| Info...            | The version under a drawing of the board, the machine, its ROM, how fast the NeXT runs, the display, the network and the board |
| Disks...           | The SCSI disks, the optical drives and the floppy drive, with Insert Disk..., New Blank Disk... and Eject (see Disks) |
| Machine...         | The machine, its ROM (Choose ROM...) and memory, the NeXTdimension's settings on a cube, Swap Command and Alternate, the mouse's speed, the NeXT's Ethernet, Variable Speed, the NeXT's CPU clock, the ARM's clock on a board that boosts |
| Startup...         | What the NeXT starts from, its tests at power-on, the boot screen and how long it stands (see Startup) |
| Display...         | The picture's size and the resolution (see Display) |
| Sound...           | The volume, the output (automatic, USB, HDMI or the headphone jack), the output playing now, and two test tones |
| Network...         | The Pi's address, its connection, the time zone and whether it applies to NeXTSTEP, and Wi-Fi with its scan (see Networking and the web UI) |
| Administration...  | The web UI, its address at start, UTCP, and the admin password (see Networking and the web UI) |
| Restart NeXT       | Switches the NeXT off and on, after asking |
| Restart Previously | Restarts the Pi once NeXTSTEP has shut down |
| Power Off          | Shuts the Pi down once NeXTSTEP has, so the power can go |
| Hide               | Closes the menu |

The Info panel shows how fast the emulation runs, as a percentage of the real machine's speed. Under 100% the Pi can't keep up with the machine.

Its Live group shows the Pi's load as a chart of lamps, one column every five seconds with the newest at the right, and each core's share as a row of lamps, as the web UI's Activity window does. A full column is every core busy, and the lamps turn orange and red as the load or a core's share nears its end.

The NeXT's settings (the machine, its ROM and memory, the disks, what it starts from) are Previous's, kept in `previous.cfg`. The menu writes them back once, as it closes, so the NeXT restarts once at most, and only where a change needs it, as in Previous's own settings dialog; each panel's note says which changes do. Previously's own settings (display, sound, network) are kept in `previously.cfg`, which the menu saves as it closes. The picture's size, the resolution, the volume, UTCP and a new admin password change at once. The sound's output, the boot screen, the Network panel's settings, and the web UI and its address in the Administration panel take effect after Previously restarts.

A settings change that needs a restart asks NeXTSTEP to shut down first. Previously recognizes its Power panel and answers Turn It Off, then starts the NeXT with the new settings once it has switched itself off. Restart Previously answers the same panel and restarts the Pi afterwards. Both keep waiting if NeXTSTEP takes longer than two minutes. A question from an application about unsaved documents still needs your answer.

### Messages

When the NeXT stops, or before it starts from a disk no drive holds, a message says so in an attention panel on the desk, without the menu. **Return** presses the button at the right, **Tab** and the arrow keys move the keyboard's ring between the two buttons, **Space** presses the one it is on, and **F12** opens the menu.

| Message          | When | Its buttons |
|------------------|------|-------------|
| Switched Off     | The NeXT has switched itself off | Power Off Previously, and Switch NeXT On |
| CPU Halted       | The NeXT's CPU halted, as it does with another machine's ROM | Previously Menu..., which opens the Machine panel, and Restart NeXT |
| Previous Stopped | Previous can't go on, for the reason it gives | Power Off Previously, and Restart Previously |
| No Start Disk    | The NeXT is set to start from SCSI Disk, Optical Disk or Floppy Disk, and no drive of that kind holds a disk | Start NeXT, which starts it as it is set, and Previously Menu..., which opens the Disks panel |

### Notifications

A notification at the top right of the NeXT's picture tells of something for 3 seconds, the web UI's address for 10 seconds: the address once the Pi has one (*Admin*), which the Administration panel's *Show Address at Start* switches off, a disk image `previous.cfg` names that isn't on the card, whose drive is then empty (named after the drive), and Previous's own notices (*Previous*). A later one of the same kind and headline takes the place of the one shown.

## Keyboard and mouse

A key reaches the NeXT as the key in the same place on a NeXT keyboard. For the NeXT's own keys, which a PC keyboard lacks, Previously uses the same keys as Previous:

| NeXT key                 | On a PC keyboard                       |
|--------------------------|----------------------------------------|
| Command                  | Windows, or Command on a Mac keyboard  |
| Alternate                | Alt                                    |
| Control                  | Control                                |
| Power                    | F10 or Delete                          |
| Sound volume down, up    | F5, F6, or End, Home                   |
| Brightness down, up      | F1, F2, or Page Down, Page Up          |

The Machine panel's *Swap Command and Alternate* swaps those two. Caps Lock holds Shift, as on a NeXT keyboard (which has none). F12 is the F12 menu. A Pi 5's power button or a Pi 500's power key shuts the Pi down once the NeXT has: it presses the NeXT's power key, NeXTSTEP asks in its Power panel, and the Pi follows once the NeXT has switched itself off.

A USB mouse is the NeXT's mouse, with its left and right buttons. Its movements are scaled, with some acceleration, as in Previous; the Machine panel's mouse speed, from Slowest to Fastest, makes it slower or faster (`fLinScale` and `fExpScale` in `previous.cfg`'s `[Mouse]` section are the exact settings).

## Startup

The F12 menu's *Startup* panel has Previous's boot options, which the NeXT keeps in its NVRAM: what it starts from (*ROM Monitor*, *SCSI Disk*, *Optical Disk*, *Floppy Disk* or *Network*), and its tests at power-on (*Memory Test*, *Extended Diagnostics*, *Power-On Test*, *Show the Display*, *Sound Out Test*, *Loop Until a Key*, *SCSI Tests* and *Verbose*). A change of these restarts the NeXT. A NeXT set to start from a disk that no drive holds says so before it starts (No Start Disk, see Messages). The ROM monitor has more: `p` sets the boot settings, `b` starts from a device, as `b sd(1,0,0)` for SCSI disk 1.

The panel's *Boot Screen* group has the boot screen's switch, *Custom Boot-Screen*, and its *Duration* slider, which sets how long the photo stands, from 1 to 10 seconds. The slider can be used while the switch is on (see The boot screen).

## Machines and speed

The Machine panel shows the three NeXTs as icons, the NeXT Computer, the NeXTcube and the NeXTstation, each with its processor and clock under it. Beside them stand the models: Standard, Turbo, Color and Turbo Color, and a model the chosen NeXT doesn't come in is disabled. The NeXT Computer has a 68030 at 25 MHz, the NeXTcube and the NeXTstation a 68040 at 25 MHz, and the Turbos one at 33 MHz, as Previous sets them. The Color models show 4096 colors, the others four grays. The memory is 8 to 128 MB, as much as the machine takes: up to 128 MB for a Turbo, 64 MB for a cube and 32 MB for a NeXTstation or a Color, each laid out in its banks as Previous's own dialog does.

The NeXT Computer and NeXTcube also have a *NeXTdimension* switch. It opens the board's group with its fixed i860XR processor at 33 MHz, 4, 16, 32 or 64 MB of memory and its own *Choose ROM...*. Each cube keeps its switch while you look at another machine. A NeXTstation has no switch because it has no NeXTbus for the board. Enabling the board or changing its memory restarts the NeXT.

Previous normally keeps the NeXT's time by its CPU: a busy NeXT on a Pi that can't keep up runs slow, clock and all. *Variable Speed* runs the NeXT's clock in real time instead while programs run, as Previous's own option does, so it keeps time whatever the Pi manages. A change of it restarts the NeXT. The panel says under the switch what it does as it stands: off, the NeXT keeps its exact clock; on, it runs as fast as the Pi can.

While Variable Speed is off, the *CPU Clock* slider under it sets the clock of the NeXT's CPU. *Original* keeps the machine's own clock, and the steps above it are 40, 50, 60 and 80 MHz. The slider offers only the steps the Pi keeps up with, as its ARM runs: up to 80 MHz from 2400 MHz on, as on a Pi 5, up to 40 MHz from 1800 MHz on, as on a Pi 4 at its boost, and none above Original below that. A change restarts the NeXT. The admin's Config Editor shows the same clock, and both write Previous's `nCpuFreq`. A clock the admin set that is none of the steps, such as 33 MHz on a NeXTstation without a Turbo, shows no step and no name beside the slider, and stays until a step is chosen. The NeXTdimension's i860 stays at its 33 MHz whatever the NeXT's CPU runs at.

A Pi 4 B of revision 1.4 or later and a Pi 400 run their ARM at up to 1800 MHz, while an older Pi 4 B runs it at up to 1500 MHz. On a board that can, the Machine panel's *ARM at 1800 MHz* switch sets which. It turns the `arm_boost=1` line under `[pi4]` in the card's `config.txt` to `arm_boost=0` and back, and the release's `config.txt` has it on. The Pi's firmware reads that line as it starts, so a change takes effect after Previously restarts. The Info panel's ARM line shows the clock the ARM runs at. Other boards show no switch, and neither does a `config.txt` without the line.

Not emulated: sound input and the laser printer. With the NeXTdimension switched on, NeXTSTEP shows its 32-bit color picture in place of the cube's own. A Pi 5 with a display on each HDMI port shows both, as a real cube with both displays does: the board's picture on one display and the cube's own MegaPixel Display on the other ([raspberry-pi-5.md](raspberry-pi-5.md)). NeXTSTEP draws on the MegaPixel Display only once you switch it on in Preferences, in *Multiple Screen Layout*, as on a real cube: select *MegaPixel*, click *On*, place it beside the NeXTdimension, click *Set* and log out. Previously does not switch it on for you and changes nothing on the NeXT's disk for it, so until you do, the second display shows NeXTSTEP's grey. Keep the NeXTdimension as screen zero, the screen with the loginwindow icon, because NeXTSTEP runs very slowly with the MegaPixel Display as screen zero. The mouse then moves from one display to the other across the edge where you placed it. On the Pi the board's i860 runs on a core of its own, beside the one the NeXT's CPU runs on, and how fast NeXTSTEP runs with it is under Speed on the Pis, below. For color without the board, choose the NeXTstation in Color or Turbo Color: 4096 colors on the same display, which NeXTSTEP shows in color as it is.

### Speed on the Pis

These are the figures measured on the project's test Pis, a Raspberry Pi 4 Model B and a Raspberry Pi 5, with NeXTSTEP 3.3. Each names the issue that records it. On any Pi, the Info panel shows how fast the NeXT runs.

- Without a NeXTdimension, NeXTSTEP waiting in its Workspace runs at the real machine's speed on the Pi 4, as a NeXTcube ([#209](https://github.com/phranck/previously-bm/issues/209)), and on the Pi 5 ([#199](https://github.com/phranck/previously-bm/issues/199)).
- With a NeXTdimension, its i860 rests while it only waits, and NeXTSTEP then runs at the real machine's speed on both Pis. While the board draws, the NeXT's CPU keeps step with the emulated i860, so a window dragged to and fro runs at about 46 percent of the real machine's speed on the Pi 4 and at its full speed on the Pi 5 ([#207](https://github.com/phranck/previously-bm/issues/207)).
- Work that reads or writes the disk a lot, such as NeXTSTEP's file system check, runs slower than the real machine. [#20](https://github.com/phranck/previously-bm/issues/20) holds the figures and the work on it.

## Display

The NeXT's MegaPixel Display is 1120x832. Previously shows it in the display's own preferred mode, as large as the screen takes at its own shape, with square pixels. Sharp pixels stay sharp where the picture's height is a whole multiple of 832 lines. At any other size the picture is scaled smoothly, so that no line is shown more often than another or left out. On a 1080p display, `scale=0.771` in `cmdline.txt` shows the NeXT's pixels one to one, with black bars around them. The display runs at 60 Hz, or at its own preferred mode's rate; the NeXT's own 68 Hz frames are shown as they come.

The F12 menu's *Display* panel sets the picture's size (*Picture Size*, 80 to 100 %, smaller for a TV that cuts off the edges), the display's mode (*Resolution*: *Automatic*, 1920 × 1080, 1280 × 720 or 1024 × 768, offered with `video_driver=kms` alone). A display that lists no mode of the chosen size keeps the mode it runs, and the log names the missing size.

### The boot screen

While the NeXT starts, the boot screen shows a photo of the NeXT that Previously emulates in place of the NeXT's picture, and the NeXT starts behind it. A NeXT Computer or a NeXTcube shows the NeXTcube, and every NeXTstation shows the NeXTstation, as the Machine panel sets it. The photo stands on a dark gradient with the wordmark under it. The gradient shows alone for half a second. Then the photo and the wordmark fade in over half a second, stand for 4 seconds, and fade out over half a second, and the NeXT's own picture shows. The Startup panel's *Duration* slider sets how long they stand, from 1 to 10 seconds (`boot_screen_seconds`). On a display that has just changed its mode, the gradient shows alone until 3 seconds after the change, so the display shows the whole boot screen. The Startup panel's *Custom Boot-Screen* switch turns the boot screen on, which it is by default, or off, and the NeXT's own picture then shows from the start (`boot_screen`). A change of either shows the next time Previously starts.

## The NeXT's network

The Machine panel's *Ethernet Connected* plugs the NeXT's Ethernet in or out (it is plugged in on a new card), and the line under it says which. The NeXT is then on a small network of its own inside Previously, with a router (SLiRP, as in Previous) that takes its connections out through the Pi's own network: turn that on too (the Network panel, below). NeXTSTEP gets its address (10.0.2.15) and its router (10.0.2.2) by itself as it starts, and can reach what the Pi can: ftp, telnet, web servers.

The network inside also has Previous's own servers: NetInfo, which NeXTSTEP asks for its settings as it starts, and an NFS server that shares the SD card with the NeXT as `nfs`, at 10.0.2.254.

NeXTSTEP also asks a time server inside Previously for the date and the time as it starts, so its clock is right from the Workspace on, as long as the Pi's own clock has been set from NTP by then (the Network panel, below). It shows them in the time zone NeXTSTEP itself is set to. That is the zone you chose in NeXTSTEP's Preferences, unless the Network panel's *Apply to NeXTSTEP* is on, which gives NeXTSTEP the Pi's zone (Networking and the web UI, below). With the NeXT's Ethernet unplugged there is no time server, and NeXTSTEP starts from the date of the last write to its disk.

To look up names, NeXTSTEP needs the file `/etc/resolv.conf` with the line below, which root creates on the NeXT. 10.0.2.3 is the DNS server inside Previously, and it passes every lookup on to your network's DNS server.

```text
nameserver 10.0.2.3
```

**Ping reaches nothing outside.** SLiRP cannot send real pings, and Previous on a desktop behaves the same. Only SLiRP's own addresses, 10.0.2.2 and 10.0.2.3, answer one. To test the network, connect to a server with telnet, ftp or a web browser instead.

The NeXT can open connections to the outside, but no other computer can open one to the NeXT.

The web UI's *Terminal* is the one way in: it opens a shell on the NeXT in the browser. The admin connects to NeXTSTEP's Telnet server through SLiRP and passes on what is typed and what the NeXT answers. The Terminal is there only while the NeXT's Ethernet is plugged in, and only a browser signed in to the admin opens it. It asks for the user name first, and NeXTSTEP then asks for the password where the account has one. The shell is told the window's size, and again whenever the window is resized. One Terminal is open at a time. `logout` ends it, and so does signing out of the admin or setting a new admin password, within a second. It has no time limit, however long it stays quiet.

On the test Pis, a Raspberry Pi 4 Model B and a Raspberry Pi 5, the NeXT reaches this network as NeXTSTEP starts: packets pass both ways through SLiRP, and Previous's NetInfo and NFS servers run ([#48](https://github.com/phranck/previously-bm/issues/48)).

## Networking and the web UI

Previously can join your network over Ethernet or Wi-Fi. The admin then serves the web UI on port 8810, or on port 8080 where it cannot have 8810, so the Pi can be looked after from any browser on the same network.

Turn it on in the F12 menu's *Network* panel: *Connection* chooses *Off*, *Ethernet* or *Wi-Fi*, and Previously takes it up after it restarts (*Restart Previously*). For Wi-Fi, *Scan* lists the networks in reach, strongest first, each secure or open and strong, good or weak. Choosing one fills in *Name* and sets the connection to Wi-Fi, and the password the Wi-Fi file has for that network stays. Type the *Password* of a secure network, and set *Country* to your two letter country code; it decides which channels are allowed. A hidden network can be typed in under *Name* instead. The menu writes `wpa_supplicant.conf` and the connection as it closes, Wi-Fi only with a network the Pi can join, so a Pi reached over Ethernet stays reachable. The scan finds nothing while Wi-Fi isn't running: choose *Wi-Fi*, restart Previously, and scan then. Or, in `cmdline.txt` (on the same single line as the other options):

- Ethernet: `network=ethernet`
- Wi-Fi: `network=wifi`, together with `wpa_supplicant.conf` in the card's root. Copy `wpa_supplicant.conf.example` to that name and fill in your network's name, password and country.

Wi-Fi needs the files in the `firmware` folder, which `make card` puts on the card.

Once the Pi has an address and the admin listens, the web UI's notification shows the address at the top right of the NeXT's picture for 3 seconds (`http://192.168.1.50:8810/ opens it from any browser on the network.`, or `http://192.168.1.50:8080/` on port 8080), and the log says the port. Open that address in a browser.

The Pi can also be reached by its name, whatever address it gets: `previously.local`, unless `hostname=` in `cmdline.txt` gives it another one. With `hostname=studio` it is `studio.local`. A name has 2 to 30 letters, digits and hyphens, and it neither starts nor ends with a hyphen. When another device on the network already answers to the name, the Pi takes `studio-2.local` instead. The log shows the name it answers to.

The admin answers to that name and to the name under the domain the router gives the Pi through DHCP, such as `studio.fritz.box`. It refuses a name under any other domain.

A Pi whose admin has no password shows a claim code of eight digits in the web UI's notification (`http://192.168.1.50/ with the admin code 12345678 opens it from any browser on the network.`), again every 20 seconds. The admin takes a password only together with that code, so only somebody who sees the screen can set it. The code holds until the password is set or the Pi restarts, and a wrong code counts as a wrong password: ten of them in five minutes lock that computer out for the rest of the five minutes. Every visit after that asks for the password.

The F12 menu's *Administration* panel sets or replaces the admin password on the Pi itself, with or without a password set before. Type the new password into *New Password* and again into *Repeat Password*, 8 to 128 characters, and choose *Set Password...*. The question that follows says that the new password replaces the current one and that every browser has to sign in again. *Cancel* has the focus first, and Return presses neither button, so only Tab and Space or a click set the password. The note under *New Password* then says how it stands: *Setting password...*, *Password changed.*, *Passwords do not match.*, *Use 8 to 128 characters.*, *Admin is not available.* or *Password could not be set.* Once it is changed, every browser signed in is signed out, and the new password works at once. Without a running admin, as with *Activate Web UI* and *UTCP* both off or no network, the note says *Admin is not available.*, and the old password stays, as it does whenever the password could not be set. Both entries are emptied as the menu opens and closes, and once the admin has the new password. Only its hash reaches `previously.password`, and neither the settings nor the log ever holds the password.

From the admin you can download and replace `previously.cfg`, `previous.cfg`, `wpa_supplicant.conf` and the saved machines, and download the log. It also handles the disk images and the machine, takes pictures of the NeXT's screen, opens a Terminal on the NeXT (above), and restarts or shuts down the Pi. A changed setting takes effect after a reboot. A restart that Previously does itself keeps every browser signed in, whether the admin, the F12 menu or NeXTSTEP's Workspace asked for it: just before it, the kernel writes the sessions with the time each has left to `previously-admin.sessions` on the card, and the next start reads that file once and removes it. No route of the admin serves the file. A power cut, a crash and a switching off keep no session, so every browser signs in again after them.

The admin also installs a new kernel for its own board: `previously-pi5.img` on a Pi 5, 500 or 500+, `previously-pi4.img` on a Pi 4 or 400. It takes the kernel as the body of one request from a client that is signed in (`POST /api/kernel`), writes it to the card as it arrives, and takes one kernel at a time. `tests/pi/testloop.py put HOST KERNEL --who NAME` sends it that way for the session that holds the test Pi's lease ([building-and-testing.md](building-and-testing.md#testing-on-the-pi)). The new kernel starts at the next restart. The card keeps the kernel in one of two places, its root and the `kernel` folder. The prefix line in `config.txt` decides which one starts: with `os_prefix=kernel/` the firmware starts the kernel in `kernel`, and nothing if that folder has none; with `#os_prefix=kernel` it starts the one in the root. A new kernel is written to the other place under a name of its own and checked against what was sent. Then the admin turns the prefix line, and only after that removes the old kernel. A power cut at any moment leaves a kernel that starts. The `kernel` folder also holds copies of the device trees from the root, which the firmware needs beside a kernel there; `make card` puts them there, and the admin never copies them. The admin installs a kernel only on a card whose `config.txt` has exactly one prefix line, `os_prefix=kernel/` or `#os_prefix=kernel`, as the release's `config.txt` has, and into `kernel` only while that folder holds every device tree of the root. On any other card it refuses the kernel and changes nothing. Before a restart, the admin checks that the place the prefix line names holds a kernel, the one just installed after an install. If it does not, the admin refuses the restart and the Pi keeps running.

The admin has no file manager for the whole card. `cmdline.txt`, `config.txt` and the firmware are changed with the card in another computer.

The HTTP server starts when either *Activate Web UI* or *UTCP* is on. To leave it off completely, set both `admin=0` and `utcp=0` in `previously.cfg`, or switch both off in the F12 menu's *Administration* panel. After two starts in a row that did not last five minutes each, the next start leaves the admin off, and the Administration panel then shows *Activate Web UI* switched off. Every restart or switching off that Previously does itself counts as a clean end and never as such a start, whether the admin asks for it (Reboot, or after a kernel install), the F12 menu (*Restart Previously*, *Power Off*) or the power button. A Pi whose admin was left off brings it back at the next start once it has run five minutes, and switching *Activate Web UI* on in the Administration panel brings it back at the next start at once.

*UTCP* in the Administration panel switches the OpenAPI and UTCP discovery documents and the native structured state and Previous-control endpoints on or off at once. It is on by default in every build and has no effect on the other admin routes. If you switch it off, enable it again on the card (`utcp=1` in `previously.cfg`) and restart Previously to use the structured endpoints again. `GET /utcp`, `GET /openapi.json` and `GET /api/test/system-state` describe the available operations and the current machine state without screenshot bytes. In the state, `menu` is `true` while the F12 menu shows. `notifications` counts the notifications Previously has posted over the NeXT's picture since the Pi started, by kind: `admin` for the admin's address and claim code, `missing_disk` for a drive without its disk, and `previous` for Previous's own. A count goes up when a notification comes, so it still shows one after the notification is gone. `secondary_core_scheduler_calls` in `kernel` counts the yields, sleeps and waits for a set event Circle's scheduler took from a core other than 0 since the Pi started. It is `0` unless the kernel has a fault, and the Pi's log names the first call from each place in the code. `hdmi_displays` in `kernel` lists the numbers of the HDMI ports a display is plugged into, such as `[1]` or `[0,1]`, and is `[]` while none is. `speed` is the latest reading of the counters by which the NeXT's speed is measured, taken a few milliseconds ago while the NeXT runs, and `null` before the emulator first runs. It has the Pi's time since it started in `uptime_microseconds`, and for the NeXT's CPU (`m68k`) and a NeXTdimension's i860 (`i860`) the `cycles` it has run and its clock in `megahertz`. `i860` is `null` without a NeXTdimension. The m68k's cycles start again from 0 when the NeXT starts again. Two readings give the NeXT's speed between them: the cycles it ran, divided by the cycles its clock gives in that time, which is how the log's speed line works it out. `disk` adds up the NeXT's disk work since the Pi started: the reads of its disk images (`file_reads`), the bytes they asked for (`file_read_bytes`) and the Pi's time inside them (`file_read_microseconds`), the same for the writes (`file_writes`, `file_write_bytes`, `file_write_microseconds`), the SCSI transfers Previous's disk model gave a wait for (`scsi_transfers`), and those waits together in the NeXT's time (`scsi_modeled_microseconds`). `profile_microseconds` adds up the Pi's time per share of the log's speed report since the Pi started, under the report's words (`frames`, `network`, `sound`, `files`, `disk`, `sleeping`). These totals never start again while the Pi runs, so two readings give the exact work between them by subtraction. `dimension` tells what a NeXTdimension's i860 is doing, and is `null` without one. Its `halted` is `true` while the i860 stands still, after a break in Previous's debugger or while the emulator pauses. `faults` counts the traps the i860 has taken for each kind of fault: an instruction it does not know (`unknown_instruction`), the `trap` instruction (`trap_instruction`), an integer overflow (`overflow`), an instruction fetch or a data access the page tables refused (`instruction_access`, `data_access`), and a floating-point result left to software (`floating_point`). `last_fault` names the kind of the last one and the `address` of the instruction that took it, and is `null` before the first. The counts start again from 0 when the NeXT starts again. `GET /api/test/events` streams the NeXT's run state as Server-Sent Events, and the UTCP operation `watch_state` names it. It sends one `state` event at once and another whenever the state changes, so a client learns of a change the moment it happens. An event names the kernel's commit, whether it is a test build, its start (`boot`) and the HDMI ports with a display (`hdmi_displays`), so plugging a display in or out is an event. It also says whether the NeXT runs, whether Previous can switch it on, how often it has started, whether a request is pending, which dialog it waits in, and what NeXTSTEP shows (`screen`): `workspace` for its Workspace, `power_panel` for its Power panel, and `other` for anything else. Its `dimension` is the state's, so the i860 halting or taking a fault is an event of its own. Its `menu` is `true` while the F12 menu shows, so opening or closing the menu is an event as well. The clocks and `secondary_core_scheduler_calls` are left out, because the clocks change every second and a loop that yields on another core counts with every turn. The admin keeps at most two of these streams open at once and refuses a third. A missing start disk can be recovered with `POST /api/test/start-from-disk`, also without a screenshot. The UTCP operation `set_drive_connection` calls `POST /api/test/drive-connection` with `slot` and `connected` to connect or disconnect an optical or floppy drive in slots 7 to 9. The operation `eject_drive` calls `POST /api/test/drive-eject` with `slot` to eject any drive in slots 0 to 9. The operation `make_blank_floppy` calls `POST /api/test/blank-floppy` with `bytes` as a string with one of `737280`, `1474560` or `2949120`, and an optional `write_protected`, to create and insert a 720 KB, 1.44 MB or 2.88 MB floppy without overwriting an existing image. All three use the F12 menu's settings path. The operation `set_dimension` calls `POST /api/test/dimension` with `enabled` and optional `memory_mb` and `rom`. It can disable a NeXTdimension without a screenshot or a ROM. A changed connection or an ejected hard disk restarts the NeXT after NeXTSTEP has shut down, while a CD-ROM, an optical disk or a floppy is ejected at once. A blank floppy goes into an already connected drive at once. If the drive was disconnected, connecting it and inserting the image take effect as the NeXT restarts after NeXTSTEP has shut down. These endpoints require the admin session and are available in every build while UTCP is enabled.

The network also sets the Pi's clock, so files saved on the card get the right date and time. Set `timezone` to your offset from UTC in minutes, for example `timezone=600` for UTC+10, or choose it under the Network panel's *Time Zone*. (Previous sets the NeXT's clock to the Pi's date and time when it starts.)

NeXTSTEP keeps its own time zone, the one you choose in its Preferences, unless the Network panel's *Apply to NeXTSTEP* switch under *Time Zone* is on. The switch is off by default (`timezone_nextstep=0`). Switched on (`timezone_nextstep=1`), it makes NeXTSTEP show its time in the Pi's zone, with or without networking. As Previously starts, it points `/private/etc/zoneinfo/localtime` at NeXTSTEP's own zone file for the Pi's zone, such as `GMT+1` for UTC+1, on each hard disk image that is in a drive and not write protected. That is what choosing that zone in NeXTSTEP's Preferences does, so a zone you chose there is replaced at every start, but its zone file stays as it was, and you can choose it again once the switch is off. NeXTSTEP has such a file for UTC and every whole hour from UTC-12 to UTC+13, all without daylight saving. For UTC+14, and for an offset with minutes in `timezone`, NeXTSTEP keeps its own zone. A disk without `localtime` is left as it is. The log says for each disk what it did. Either way, the Pi's own clock follows `timezone`, and a change of the switch takes effect after Previously restarts.

## Options

`cmdline.txt` is a single line of `name=value` options separated by spaces. The F12 menu saves the options it changes to `previously.cfg`, one `name=value` per line, and those win over `cmdline.txt`. The admin replaces `previously.cfg`. Everything about the emulated machine is in Previous's settings, `previous.cfg`, which the F12 menu changes.

| Option              | Values                       | Default  | What it does |
|---------------------|------------------------------|----------|--------------|
| `aspect`            | number                       | `1.0`    | Multiplies the width of the picture |
| `scale`             | 0.1 to 1.0                   | `1.0`    | Size of the picture as a fraction of what the screen takes (the Display panel's *Picture Size*; less for a TV that cuts off the edges) |
| `resolution`        | `auto`, `1920x1080`, `1280x720`, `1024x768` | `auto` | Pi 4 and 5, with `video_driver=kms`: the display's mode (the Display panel's *Resolution*); `auto` is the display's own preferred mode from its EDID, and `1024x768` is taken from the modes the EDID describes itself, as it has no CTA-861 code |
| `video_driver`      | `kms`, `hvs`, `firmware`     | `kms`    | Pi 4 and 5: `kms` sets the display mode itself (60 Hz); `hvs` leaves the mode set in `config.txt`; `firmware` uses the firmware's framebuffer, if the others give trouble (see [raspberry-pi-4.md](raspberry-pi-4.md) and [raspberry-pi-5.md](raspberry-pi-5.md)) |
| `boot_screen`       | `0`, `1`                     | `1`      | The boot screen while the NeXT starts (the Startup panel's *Custom Boot-Screen*; see The boot screen). `still` and `animated` read as `1` |
| `boot_screen_seconds` | 1 to 10                    | `4`      | How long the boot screen's photo stands, in seconds (the Startup panel's *Duration*); a value outside the range counts as `4` |
| `sound`             | `0`, `1`                     | `1`      | Sound on or off |
| `volume`            | 0 to 100                     | `100`    | Sound volume (the Sound panel's *Volume*) |
| `audio_out`         | `auto`, `usb`, `hdmi`, `headphones` | `auto` | Where the sound goes (`auto`: a USB sound device, else HDMI where a display is plugged in, else the headphone jack if the display takes no sound; `usb`: a USB sound device alone, and no sound without one, which the log says). With `auto` and `usb` a USB sound device plugged in while NeXTSTEP runs takes the sound over, on any socket. Once it is removed, `auto` goes back to HDMI and `usb` plays nothing until one is plugged in again. With `auto` the sound moves from HDMI to the headphone jack once the display has been gone for a second, where the board has a jack. A display plugged into either HDMI port takes the sound back a second later, unless a USB sound device plays or `headphones` asks for the jack. The Sound panel's *Output* sets it, and writes `analog` for the headphone jack. Its *Playing On* names the output playing now, and changes while the panel is open |
| `audio_buffer_ms`   | 20 to 500                    | `120`    | Sound buffer; raise it if the sound breaks up. The Pi 5 keeps at least 64 ms on HDMI |
| `enable_logging`    | `off`, `uart`, `file`        | `off`    | Where the log goes (see Logging) |
| `scsi_led_gpio`     | BCM GPIO 0 to 27, except 14, 15 and the `gpiofanpin`; negative disables it | `-1` | External LED that pulses on each NeXT SCSI sector read or write (see SCSI activity LED) |
| `fan`               | `hold`, `onoff`              | `hold`   | Pi 5 and CM5: how the fan on the fan connector runs (the Cooling panel). `hold` keeps it running and sets its speed so that the SoC stays at `fan_target`; `onoff` switches it on at `fan_on_temp` and off at `fan_off_temp` (see [raspberry-pi-5.md](raspberry-pi-5.md)). The older `interval` counts as `onoff`, and `continuous` and any other value as `hold`. Takes effect within 2 seconds |
| `fan_target`        | 40 to 80                     | `55`     | Pi 5 and CM5: the SoC's temperature in °C that `hold` keeps (the Cooling panel's Target slider, in steps of 5). Without it, `continuous` holds `fan_on_temp`. Any other value counts as `55`. Takes effect within 2 seconds |
| `fan_on_temp`       | 40 to 80                     | `60`     | Pi 5 and CM5: the SoC's temperature in °C at which `onoff` switches the fan on (the Cooling panel's On slider, in steps of 5). A value outside the range counts as `60`. Takes effect within 2 seconds |
| `fan_off_temp`      | 35 to 75, below `fan_on_temp` | `fan_on_temp` less 5 | Pi 5 and CM5: the SoC's temperature in °C at which `onoff` switches the fan off (the Cooling panel's Off slider, in steps of 5). Any other value counts as 5 below `fan_on_temp`. Takes effect within 2 seconds |
| `network`           | `off`, `ethernet`, `wifi`    | `off`    | Networking (see Networking and the web UI) |
| `admin`             | `0`, `1`                     | `1`      | The admin, the web UI on port 8810, when networking is on (the Administration panel's *Activate Web UI*). After two starts that did not last five minutes each, the next start leaves it off. The first request after a start counts like a start until five more minutes have passed, so two starts in a row whose first request took the Pi down leave it off as well; five minutes of that start bring it back at the following one, and so does switching the Administration panel's *Activate Web UI* on (the count is `starts=N` in `previously-admin.starts` on the card) |
| `admin_address`     | `0`, `1`                     | `1`      | The admin's address in its notification at each start (the Administration panel's *Show Address at Start*); the claim code of an admin without a password shows either way |
| `utcp`              | `0`, `1`                     | `1`      | OpenAPI and UTCP discovery and the native structured state and Previous-control endpoints in every build (the Administration panel's *UTCP*); takes effect at once |
| `timezone`          | minutes east of UTC          | `0`      | Time zone of the Pi's clock, and of NeXTSTEP's where `timezone_nextstep` is on |
| `timezone_nextstep` | `0`, `1`                     | `0`      | Sets NeXTSTEP to its own zone file of `timezone` at each start, in place of the zone chosen in NeXTSTEP's Preferences (the Network panel's *Apply to NeXTSTEP*) |
| `usbpowerdelay`     | milliseconds                 | Circle's | Circle: wait for USB devices to power up (by default 300 ms, 510 ms behind a hub) |
| `panel_info_at`, `panel_disks_at`, `panel_machine_at`, `panel_startup_at`, `panel_display_at`, `panel_sound_at`, `panel_network_at`, `panel_administration_at`, `panel_cooling_at` | `column,row` | none | Where the F12 menu's panel was left, as its top left corner in the menu's picture. The F12 menu writes it after the panel's title bar was dragged. Without it, or where the panel no longer fits there, the panel opens beside the menu |

## Logging

Previously logs what it is doing, which helps when something doesn't work: the version, the display and sound set up, the ROMs found, devices coming and going, network status, and Previous's own messages (the ROM loaded, disks inserted, anything it didn't like). Every 10 seconds it notes how fast the NeXT runs, the Pi's CPU clock and temperature, and what part of the emulator's time went to the picture, the network, sound, saving written files to the card, reading and writing the NeXT's disks, and waiting. Choose where it goes with `enable_logging` in `cmdline.txt`:

- **Off** (the default, also when `enable_logging` isn't set): no log.
- **UART**: the serial port, GPIO14 TX and GPIO15 RX at 115200 baud, on every board including the Pi 5. It needs a USB serial adapter.
- **File**: `previously.log` in the root of the SD card, and nothing on the serial port. The serial port is slow enough to hold the emulator back while it writes, so the two are never written together; choose **UART** to read the log there. The file starts with what was logged since boot, and is written to the card every few seconds, so it is complete after a crash, a hang or switching off. Once it reaches 1 MiB, it is renamed to `previously.log.old`, which replaces the older one, and `previously.log` starts anew. So the card holds at most 2 MiB of log, and the boot before a failed start is still there. While one of the two files is being downloaded, it cannot be renamed or replaced, so `previously.log` grows on and is renamed once the download ends; past 2 MiB it starts anew. The admin's Log window shows both: **Current log** is `previously.log` and **Older log** is `previously.log.old`. Download `previously.log` from the admin to send with a bug report, and `previously.log.old` with it where the start before matters. A core of its own writes the log, so the picture never waits for the card. The NeXT's disks share the card with the log, so switch it off once you have what you need.

## Troubleshooting

**"No ROM for the NeXT Computer" (or another machine)**: there is no ROM for the machine in the card's `roms` folder (see ROMs). Copy yours there.

**"The NeXT's CPU halted"**: usually a ROM that isn't the machine's (a 2.x or 3.x ROM on the 68030 NeXT Computer, or the other way round). The CPU Halted message's *Previously Menu...* opens the Machine panel: choose the machine again, which sets its CPU, and check its ROM with *Choose ROM...*.

**The NeXT stops at the "NeXT>" prompt**: that is its ROM monitor, where a NeXT with no disk to start from ends up. Insert a disk image with NeXTSTEP (the Disks panel, SCSI Disk 0, *Insert Disk...*), which restarts it from that disk; or type `b` and Enter at the prompt to start from the boot device (the Startup panel).

**"No Start Disk"**: the NeXT is set to start from a disk that no drive holds. *Previously Menu...* opens the Disks panel to put one in, and *Start NeXT* starts it as it is set; the Startup panel's *Start From* sets *ROM Monitor* to start without a disk.

**"boot sd(0,0,0)" and nothing more**: the NeXT is waiting for a SCSI disk that isn't there (a Turbo's ROM waits a long time for one to spin up). Insert one, or set the Startup panel's *Start From* to *ROM Monitor*.

**The mouse pointer is too fast or too slow**: the Machine panel's mouse speed.

**No picture**: uncomment `hdmi_safe=1` in `config.txt`. If that works, your display doesn't accept 1080p at 60 Hz; try another `hdmi_mode`. If the picture goes once Previously starts, put `resolution=1920x1080` into `cmdline.txt`, or into `previously.cfg`, which the admin replaces.

**No sound over HDMI**: try `hdmi_drive=2` in `config.txt`, or `audio_out=hdmi` in `cmdline.txt`.

**No sound from a USB sound device**: check that `audio_out` is `auto` or `usb`, and unplug the device and plug it in again. The device has to play 48000 Hz. The log names the output that plays by the device's product name, as `<name> sound, 48000 Hz`, says `<name> removed` when it is unplugged, and warns of a device that doesn't start. A device that didn't start is tried again once it is unplugged and plugged in again.

**Sound breaks up, or the speed in the Info panel is under 100%**: the Pi can't keep up with that machine. The NeXT Computer (68030, 25 MHz) and the 68040 machines at 25 MHz take less than the Turbos (33 MHz). For the sound alone, raise `audio_buffer_ms` in `cmdline.txt`, e.g. to 200.

**The TV cuts off the edges of the picture**: many TVs enlarge the picture and crop its edges (overscan). Make the Display panel's *Picture Size* smaller (90% usually does), or turn overscan off on the TV ("Just Scan", "Screen Fit" or "1:1").

**Keyboard or mouse not working**: unplug it and plug it in again; devices can come and go while the emulator runs. Some keyboards need a longer `usbpowerdelay` (add `usbpowerdelay=1000` to `cmdline.txt`).
