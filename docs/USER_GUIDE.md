# Previously User Guide

Previously turns a Raspberry Pi 4 or 5 into a NeXT: the NeXT Computer (the
68030 Cube), the NeXTcube, NeXTstation and their Turbo and Color models.
It runs the Previous emulator on the bare hardware, so it starts in a couple
of seconds and can be switched off at any time.

Previously is new: it has been tested in the desktop simulator, not yet on a
Raspberry Pi. How fast NeXTSTEP runs on a Pi is not known yet.

## The SD card

| File or folder   | What it is                                                  |
|------------------|-------------------------------------------------------------|
| `previously-pi4.img`, `previously-pi5.img` | Previously for the Pi 4 and Pi 400, and the Pi 5, 500 and 500+ |
| `start4.elf`, `fixup4.dat`, `armstub8-rpi4.bin`, `*.dtb`, `overlays/` | Raspberry Pi firmware (the Pi 5's own is in its EEPROM) |
| `config.txt`     | Raspberry Pi firmware settings: the display mode            |
| `cmdline.txt`    | Previously's options (see Options)                              |
| `previously.cfg`     | Settings changed in Previously's menu (written by Previously)       |
| `previous.cfg`   | Previous's settings: the machine, ROMs, memory, the disks (written when the menu changes them, and by a start that finds none or has to change one) |
| `roms/`          | The NeXT's ROMs: your own (see ROMs)                        |
| `disks/`         | For your disk images (any folder works)                     |
| `Documents/Pictures/` | Pictures of the NeXT's screen taken in the HTTP admin, as `Screen YYYY-MM-DD HH.MM.SS.png` in the Pi's local time (written by Previously) |
| `firmware/`      | Wi-Fi firmware                                              |

The NeXT writes straight to its disk images on the card, and Previously pushes what it wrote out to the card two seconds after the NeXT stopped writing, and at the latest five seconds after the first write that waits while it keeps writing. Shutting NeXTSTEP down first keeps its disk tidy: Power Off in the Workspace, F10 (the NeXT's power key) and then Turn It Off, or the Pi 5's power button and the menu's Power Off, which press the NeXT's power key and switch the Pi off once the NeXT has switched itself off. Switching the Pi off without that leaves NeXTSTEP's disk marked as not shut down, and the next start checks the whole file system, as on a real NeXT.

## ROMs

A NeXT starts from its ROM. NeXT's ROMs are copyrighted and not included:
copy images of yours into the card's `roms` folder (see
[ROMS.txt](ROMS.txt)). Previously finds them by size: 64K for the NeXT Computer
(ROM 0.8 to 1.2), 128K for the 68040 machines (ROM 2.x) and the Turbos
(ROM 3.x, told by a name with "3." in it, as `Rev_3.3_v74.BIN`). Another can
be chosen in the menu: *Machine*, *ROM*.

A new card's NeXT starts in its ROM monitor, the `NeXT>` prompt (`help`
there lists its commands), until a hard disk is put in SCSI disk 0 (see
Disks); then it starts from that disk.

## Disks

*Disks* in the menu has the NeXT's drives:

- **SCSI Disk 0 to 6**: each a hard disk, a CD-ROM or a floppy drive, with
  a disk image. NeXTSTEP and OPENSTEP are installed on a hard disk image
  (a raw image of the whole disk), of at most 2 GB on the Pi (the C library
  Previously uses can't go further into a file). Inserting a hard disk in SCSI
  disk 0 also makes the NeXT start from it (*Machine*, *Boot*, *Start From*
  chooses otherwise).
- **Optical Drive 0, 1**: the NeXT Computer's magneto-optical drives, with
  optical disk images.
- **Floppy Drive**: the 2.88 MB floppy drive of the 68040 machines.

The menu offers the files whose names end in a disk image's extension: `.dd`, `.dsk`, `.hd`, `.img`, `.raw` or `.sd` for a hard disk, `.cdr` or `.iso` for a CD-ROM, `.od` for an optical disk and `.fd` for a floppy.

Changing a hard disk restarts the NeXT.

**Blank disks**: *Create a Blank Hard Disk...* (in a SCSI disk's menu) and
*Create a Blank Disk...* (the floppy drive's) make an empty disk image in
the card's `disks` folder and insert it, for installing NeXTSTEP on (from
a CD-ROM image in another SCSI disk) or for more space. The sizes are those
of the NeXT's own drives, which Previous recognises: 105 MB to 2.8 GB hard
disks (the two "early NeXTSTEP" ones for NeXTSTEP before 2.0), and 720 KB,
1.44 MB and 2.88 MB floppies. NeXTSTEP's BuildDisk (or Disk.app) then
labels and formats it. A big one takes a while to write to the SD card;
the menu shows how far it is.

## The menu

**F12** opens the menu, and the NeXT stops while it's open. The arrow keys move, **Enter** chooses, **Esc** goes back, and F12 again closes it.

| Item          | What it has |
|---------------|-------------|
| Disks         | SCSI disks, optical drives and the floppy drive; blank disks |
| Restart       | Switching the NeXT off and on |
| Machine       | The machine, its ROM, memory, what it starts from (Boot), variable speed, swapping Command and Alt, mouse speed |
| Video         | Screen size, resolution |
| Sound         | Volume, HDMI or the headphone jack |
| Network       | The Pi's Ethernet or Wi-Fi, the web UI |
| About         | Versions, the machine, the display, how fast the emulation runs |

The menu's last line shows how fast the emulation runs, as a percentage of
the real machine's speed. Under 100% the Pi can't keep up with the machine.

The NeXT's settings (machine, ROM, disks) are Previous's, kept in
`previous.cfg`; a change that needs it restarts the NeXT, as in Previous's
own settings dialog. Previously's own (video, sound, network) are kept in
`previously.cfg`.

## Keyboard and mouse

Keys go to the NeXT by where they are on the keyboard. The NeXT's keys the host
keyboard doesn't have, as in Previous:

| PC key                   | NeXT key                  |
|--------------------------|---------------------------|
| Windows (Command on a Mac keyboard) | Command        |
| Alt                      | Alternate                 |
| Control                  | Control                   |
| F10 or Delete            | Power                     |
| F5 and F6, End and Home  | Sound volume down and up  |
| F1 and F2, Page Down and Page Up | Brightness down and up |

*Machine*, *Swap Command and Alt* swaps those two. Caps Lock holds Shift, as on a NeXT keyboard (which has none). F12 is Previously's menu. The Pi's own power key (a Pi 400's Fn+F10) shuts the Pi down once the NeXT has: it presses the NeXT's power key, NeXTSTEP asks in its Power panel, and the Pi follows once the NeXT has switched itself off.

A USB mouse is the NeXT's mouse, with its left and right buttons. Its
movements are scaled, with some acceleration, as in Previous;
*Machine*, *Mouse Speed* makes it slower or faster (`fLinScale` and
`fExpScale` in `previous.cfg`'s `[Mouse]` section are the exact
settings).

## Boot

*Machine*, *Boot* has Previous's boot options, which the NeXT keeps in its
NVRAM: what it starts from (the ROM monitor, a SCSI disk, the network, an
optical disk or the floppy), and its power-on tests (the memory test, the
power-on test with its sound and SCSI parts, verbose output, extended
diagnostics). A change restarts the NeXT. The ROM monitor has more: `p`
sets the boot settings, `b` starts from a device, as `b sd(1,0,0)` for SCSI
disk 1.

## Machines and speed

*Machine*, *Machine* chooses the NeXT, each with its own CPU, as Previous
sets them: the NeXT Computer's 68030 at 25 MHz, the 68040 at 25 MHz in the
NeXTcube and NeXTstation, at 33 MHz in the Turbos. The Color models show
4096 colours, the others four greys. *Memory* is 8 to 128 MB.

Previous normally keeps the NeXT's time by its CPU: a busy NeXT on a Pi
that can't keep up runs slow, clock and all. *Variable Speed* runs the
NeXT's clock in real time instead while programs run, as Previous's own
option does, so it keeps time whatever the Pi manages.

Not emulated: sound input, the laser printer, and the NeXTdimension board (the NeXTcube's
32-bit colour graphics board with its own Intel i860, planned for later).
For colour, choose the NeXTstation Color or NeXTstation Turbo Color: 4096
colours on the same display, which NeXTSTEP shows in colour as it is.

## Display

The NeXT's MegaPixel Display is 1120x832. Previously shows it in the display's own preferred mode, as large as the screen takes at its own shape, with square pixels. Sharp pixels stay sharp where the picture's height is a whole multiple of 832 lines. At any other size the picture is scaled smoothly, so that no line is shown more often than another or left out. On a 1080p display, `scale=0.771` in `cmdline.txt` shows the NeXT's pixels one to one, with black bars around them. The display runs at 60 Hz, or at its own preferred mode's rate; the NeXT's own 68 Hz frames are shown as they come.

## The NeXT's network

*Machine*, *Ethernet Connected* plugs the NeXT's Ethernet in or out (it is
plugged in on a new card). The NeXT is then on a small
network of its own inside Previously, with a router (SLiRP, as in Previous)
that takes its connections out through the Pi's own network: turn that on
too (*Network*, below). NeXTSTEP gets its address (10.0.2.15) and its
router (10.0.2.2) by itself as it starts, and can reach what the Pi can:
ftp, telnet, web servers.

The network inside has Previous's own servers too, which NeXTSTEP asks for
its settings as it starts (NetInfo), and an NFS server sharing the SD card
with the NeXT (as `nfs`, at 10.0.2.254).

NeXTSTEP also asks a time server inside Previously for the date and the time as it starts, so its clock is right from the Workspace on, as long as the Pi's own clock has been set from NTP by then (*Network*, below). It shows them in the time zone NeXTSTEP itself is set to, not the one in Previously's *Network* panel, which is the Pi's. With the NeXT's Ethernet unplugged there is no time server, and NeXTSTEP starts from the date of the last write to its disk.

For names to resolve, create `/etc/resolv.conf` on the NeXT (as root)
with this line (10.0.2.3 is the DNS server inside Previously, which passes
lookups on to your network's):

    nameserver 10.0.2.3

**Ping won't work** to anything outside: SLiRP can't send real pings
(Previous on a desktop is the same), so only its own addresses, 10.0.2.2
and 10.0.2.3, answer. Connections to servers (telnet, ftp, the web) work:
test the network with one of those.

Nothing comes in from outside: the NeXT can connect out, but other
computers can't connect to it.

Tested on a Raspberry Pi 5 with OPENSTEP 4.2.

## Networking and the web UI

Previously can join your network over Ethernet or Wi-Fi. The admin then serves the web UI on port 80, so the Pi can be looked after from any browser on the same network.

Turn it on in the menu's *Network*. For Ethernet, set *Network* to Ethernet
and reboot. For Wi-Fi, choose *Scan for Wi-Fi Networks*: the first time,
it offers to switch Wi-Fi on and reboot; after that it lists the networks
it can hear, strongest first. Pick yours: it fills in *Wi-Fi Network*, and
if the network needs a password, *Wi-Fi Password* is next. Then reboot.
Set *Wi-Fi Country* to your two letter country code too; it decides which
channels are allowed. A hidden network can be typed in under *Wi-Fi
Network* instead. Or, in `cmdline.txt` (on the same single line as the
other options):

- Ethernet: `network=ethernet`
- Wi-Fi: `network=wifi`, and copy `wpa_supplicant.conf.example` to
  `wpa_supplicant.conf` in the root of the card with your network's name,
  password and country.

Wi-Fi needs the files in the `firmware` folder, which `make card` puts
there.

Once the Pi has an address, it is shown at the bottom of the screen for a
few seconds (`WEB UI: HTTP://192.168.1.50/`) and written to the log.
Open that address in a browser.

The Pi can also be reached by its name, whatever address it gets: `previously.local`, unless `hostname=` in `cmdline.txt` gives it another one. With `hostname=studio` it is `studio.local`. A name has 2 to 30 letters, digits and hyphens, and it neither starts nor ends with a hyphen. When another device on the network already answers to the name, the Pi takes `studio-2.local` instead. The log shows the name it answers to.

The admin answers to that name and to the name under the domain the router gives the Pi through DHCP, such as `studio.fritz.box`. It refuses a name under any other domain.

A Pi whose admin has no password shows a claim code of eight digits at the bottom of the screen (`ADMIN CODE: 12345678 AT HTTP://192.168.1.50/`), again every 20 seconds. The admin takes a password only together with that code, so only somebody who sees the screen can set it. The code holds until the password is set or the Pi restarts, and a wrong code counts as a wrong password: ten of them in five minutes lock that computer out for the rest of the five minutes. Every visit after that asks for the password.

From the admin you can download and replace `previously.cfg`, `previous.cfg`, `wpa_supplicant.conf` and the saved machines, and download the log. It also handles the disk images and the machine, takes pictures of the NeXT's screen, and restarts or shuts down the Pi. A changed setting takes effect after a reboot.

The admin also installs a new kernel for its own board: `previously-pi5.img` on a Pi 5, 500 or 500+, `previously-pi4.img` on a Pi 4 or 400. It takes the kernel in pieces from a client that is signed in (`POST /api/kernel`), and `tests/pi/testloop.py put HOST KERNEL --who NAME` sends it that way for the session that holds the test Pi's lease ([BUILDING.md](BUILDING.md#testing-on-the-pi)). The new kernel starts at the next restart. The card keeps the kernel in one of two places, its root and the `kernel` folder. The prefix line in `config.txt` decides which one starts: with `os_prefix=kernel/` the firmware starts the kernel in `kernel`, and nothing if that folder has none; with `#os_prefix=kernel` it starts the one in the root. A new kernel is written to the other place under a name of its own and checked against what was sent. Then the admin turns the prefix line, and only after that removes the old kernel. A power cut at any moment leaves a kernel that starts. The `kernel` folder also holds copies of the device trees from the root, which the firmware needs beside a kernel there; `make card` puts them there, and the admin never copies them. The admin installs a kernel only on a card whose `config.txt` has exactly one prefix line, `os_prefix=kernel/` or `#os_prefix=kernel`, as the release's `config.txt` has, and into `kernel` only while that folder holds every device tree of the root. On any other card it refuses the kernel and changes nothing. Before a restart, the admin checks that the place the prefix line names holds a kernel, the one just installed after an install. If it does not, the admin refuses the restart and the Pi keeps running.

The admin has no file manager for the whole card. `cmdline.txt`, `config.txt` and the firmware are changed with the card in another computer.

To network without the admin, set `admin=0` or switch *Web UI* off in the menu's *Network*. After two starts in a row that did not last five minutes each, the next start leaves the admin off. A restart the admin asks for, such as Reboot or after a kernel install, counts as a clean end and never as such a start. A Pi whose admin was left off brings it back at the next start once it has run five minutes.

The network also sets the Pi's clock, so files saved on the card get the
right date and time. Set `timezone` to your offset from UTC in minutes, for
example `timezone=600` for UTC+10. (Previous sets the NeXT's clock to the Pi's date and time when it starts.)

NeXTSTEP shows its time in the same zone, with or without networking. As the Pi starts, it writes the zone into
`/private/etc/zoneinfo/localtime` on each hard disk image that is in a drive and not write protected, so a zone you
chose in NeXTSTEP's Preferences is replaced by the Pi's at every start. NeXTSTEP's zone is fixed, with no daylight
saving. A disk without that file is left as it is, and the log says so.

## Options

`cmdline.txt` is a single line of `name=value` options separated by spaces.
Previously's menu saves the options it changes to `previously.cfg`, one
`name=value` per line, and those win over `cmdline.txt`. The admin replaces
`previously.cfg`. Everything about the emulated machine is in
Previous's settings, `previous.cfg`, which the menu changes.

| Option              | Values                       | Default  | What it does |
|---------------------|------------------------------|----------|--------------|
| `aspect`            | number                       | `1.0`    | Multiplies the width of the picture |
| `scale`             | 0.1 to 1.0                   | `1.0`    | Size of the picture as a fraction of what the screen takes (Video, Screen Size; less for a TV that cuts off the edges) |
| `resolution`        | `auto`, `1920x1080`, `1280x720` | `auto` | Pi 4 and 5, with `video_driver=kms`: the display's mode (Video, Resolution); `auto` is the display's own preferred mode from its EDID |
| `video_driver`      | `kms`, `hvs`, `firmware`     | `kms`    | Pi 4 and 5: `kms` sets the display mode itself (60 Hz); `hvs` leaves the mode set in `config.txt`; `firmware` uses the firmware's framebuffer, if the others give trouble (see [PI4.md](PI4.md) and [PI5.md](PI5.md)) |
| `sound`             | `0`, `1`                     | `1`      | Sound on or off |
| `volume`            | 0 to 100                     | `100`    | Sound volume |
| `audio_out`         | `auto`, `usb`, `hdmi`, `headphones` | `auto` | Where the sound goes (`auto`: a USB sound device, else HDMI, else the headphone jack if the display takes no sound; `usb`: a USB sound device alone, and no sound without one, which the log says). With `auto` and `usb` a USB sound device plugged in while NeXTSTEP runs takes the sound over, on any socket. Once it is removed, `auto` goes back to HDMI and `usb` plays nothing until one is plugged in again |
| `audio_buffer_ms`   | 20 to 500                    | `120`    | Sound buffer; raise it if the sound breaks up. The Pi 5 keeps at least 64 ms on HDMI |
| `enable_logging`    | `off`, `uart`, `file`        | `off`    | Where the log goes (see Logging) |
| `network`           | `off`, `ethernet`, `wifi`    | `off`    | Networking (see Networking and the web UI) |
| `admin`             | `0`, `1`                     | `1`      | The admin, the web UI on port 80, when networking is on. After two starts that did not last five minutes each, the next start leaves it off; five minutes of that start bring it back at the following one (the count is `starts=N` in `previously-admin.starts` on the card) |
| `timezone`          | minutes east of UTC          | `0`      | Time zone of the Pi's clock and of NeXTSTEP's |
| `usbpowerdelay`     | milliseconds                 | Circle's | Circle: wait for USB devices to power up (by default 300 ms, 510 ms behind a hub) |

## Logging

Previously logs what it is doing, which helps when something doesn't work:
the version, the display and sound set up, the ROMs found, devices coming
and going, network status, and Previous's own messages (the ROM loaded,
disks inserted, anything it didn't like). Every 10 seconds it notes how
fast the NeXT runs, the Pi's CPU clock and temperature, and what part of
the emulator's time went to the picture, the network, sound and waiting.
Choose where it goes with `enable_logging` in `cmdline.txt`:

- **Off** (the default, also when `enable_logging` isn't set): no log.
- **UART**: the serial port, GPIO14 TX and GPIO15 RX at 115200 baud
  (all boards, the Pi 5 too). Needs a USB serial adapter.
- **File**: the serial port, and `previously.log` in the root of the SD card. The file starts with what was logged since boot, and is written to the card every few seconds, so it is complete after a crash, a hang or switching off. Once it reaches 1 MiB, it is renamed to `previously.log.old`, which replaces the older one, and `previously.log` starts anew. So the card holds at most 2 MiB of log, and the boot before a failed start is still there. Download `previously.log` from the admin to send with a bug report; `previously.log.old` is on the card. Writing the log costs a little time on each frame, so switch it off once you have what you need.

## Troubleshooting

**"No ROM for the NeXT Computer" (or another machine)**: there is no ROM
for the machine in the card's `roms` folder (see ROMs). Copy yours there.

**"The NeXT's CPU halted"**: usually a ROM that isn't the machine's (a 2.x
or 3.x ROM on the 68030 NeXT Computer, or the other way round). Choose the
machine again in the menu (Machine, Machine), which sets its CPU, and
check Machine, ROM.

**The NeXT stops at the "NeXT>" prompt**: that is its ROM monitor, where a
NeXT with no disk to start from ends up. Insert a disk image with NeXTSTEP
(Disks, SCSI Disk 0), which restarts it from that disk; or type `b` and
Enter at the prompt to start from the boot device (Machine, Boot).

**"boot sd(0,0,0)" and nothing more**: the NeXT is waiting for a SCSI disk
that isn't there (a Turbo's ROM waits a long time for one to spin up).
Insert one, or set Machine, Boot, Start From to the ROM Monitor.

**The mouse pointer is too fast or too slow**: Machine, Mouse Speed.

**No picture**: uncomment `hdmi_safe=1` in `config.txt`. If that works, your display doesn't accept 1080p at 60 Hz; try another `hdmi_mode`. If the picture goes once Previously starts, put `resolution=1920x1080` into `cmdline.txt`, which the web UI can edit.

**No sound over HDMI**: try `hdmi_drive=2` in `config.txt`, or `audio_out=hdmi` in `cmdline.txt`.

**No sound from a USB sound device**: check that `audio_out` is `auto` or `usb`, and unplug the device and plug it in again. The device has to play 48000 Hz. The log names the output that plays by the device's product name, as `<name> sound, 48000 Hz`, says `<name> removed` when it is unplugged, and warns of a device that doesn't start. A device that didn't start is tried again once it is unplugged and plugged in again.

**Sound breaks up, or the menu's speed line is under 100%**: the Pi can't
keep up with that machine. The NeXT Computer (68030, 25 MHz) and the
68040 machines at 25 MHz take less than the Turbos (33 MHz). For the sound
alone, raise `audio_buffer_ms` in `cmdline.txt`, e.g. to 200.

**The TV cuts off the edges of the picture or the menu**: many TVs enlarge
the picture and crop its edges (overscan). Make *Video*, *Screen Size*
smaller (90% usually does), or turn overscan off on the TV ("Just Scan",
"Screen Fit" or "1:1").

**Keyboard or mouse not working**: unplug it and plug it in again; devices
can come and go while the emulator runs. Some keyboards need a longer
`usbpowerdelay` (add `usbpowerdelay=1000` to `cmdline.txt`).
