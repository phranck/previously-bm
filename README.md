# Previously

Previously is a bare metal NeXT Computer, NeXTcube and NeXTstation emulator for
the Raspberry Pi 4 and 5. It runs the
[Previous](https://previous.alternative-system.com/) emulator directly on the
hardware, with no Linux underneath, the same way
[BMC64](https://github.com/randyrossi/bmc64) does for the Commodore 64,
[BMA800XL](https://github.com/aminch/bma800xl) for the Atari 800XL,
[BMCoco](https://github.com/jhonnaker1/bmcoco) for the Tandy Color Computer,
[BMApple2](https://github.com/jhonnaker1/bmapple2) for the Apple II and
[BMAtariST](https://github.com/jhonnaker1/bmatarist) for the Atari ST.

Previously is based on BMAtariST, which is based on BMApple2, BMCoco,
[BMA800XL](https://github.com/aminch/bma800xl) by Adam Minchinton, and
[BMC64](https://github.com/randyrossi/bmc64) by Randy Rossi. The emulator is
replaced by Previous (itself based on Hatari); the kernel, display, sound
and network come from those projects.

Previously wouldn't be possible without the work behind the open source
projects it builds on. Thanks to their authors and contributors for making
it available; see the [third-party](docs/THIRD_PARTY.md) acknowledgements.

**Status: early.** Previously boots the NeXT's ROMs and NeXTSTEP 3.3 in the desktop
simulator (`boards/desktop/`), and its kernels build, but it has not yet been
run on a Raspberry Pi, and its speed there is not known.

- Emulates the NeXT Computer (68030), NeXTcube, NeXTcube Turbo, NeXTstation, NeXTstation Turbo, NeXTstation Color and NeXTstation Turbo Color, chosen in the F12 menu
- SCSI hard disk, CD-ROM and floppy images, optical (MO) disks and the floppy
  drive, as Previous has them
- The MegaPixel Display's 1120x832, in four greys or 4096 colours, in the display's own mode with square pixels
- USB keyboards (keys go to the NeXT by where they are) and mice
- The NeXT's own network (the F12 menu's Machine panel, Ethernet Connected), through the Pi's Ethernet or Wi-Fi: NeXTSTEP gets its address by itself, reaches what the Pi does and sets its clock from the Pi's
- The power button and the F12 menu's Power Off shut NeXTSTEP down first and then switch the Pi off; switching the Pi off without that makes NeXTSTEP check its disk at the next start, as a real NeXT does
- The F12 menu, in NeXTSTEP's look, for the disks (blank ones too), the machine, its ROM and memory, what it starts from, the keyboard and the mouse, the display and the boot screen, sound and network, with messages when the NeXT stops and notifications over its picture
- Optional Ethernet or Wi-Fi with the admin, a web UI on port 80 (8080 where 80 cannot be listened on) behind a password: the settings, the disks, the machine, pictures of the screen, a new kernel and a restart, from a browser. The F12 menu's Network panel switches it on and off.

Not emulated (yet): sound input. The NeXTdimension, the NeXTcube's 32-bit color graphics board with its own Intel i860, is emulated on a NeXT Computer or NeXTcube: switch it on in the F12 menu's Machine panel. On the Pi its i860 runs on a core of its own, beside the one the NeXT's CPU runs on. The i860 is emulated more slowly than the real processor runs, and the NeXT's CPU keeps step with it, so NeXTSTEP slows down while the board draws: a window dragged to and fro runs at about 60 percent of full speed on a Pi 4 and at full speed on a Pi 5. While the board only waits, its i860 rests and NeXTSTEP runs at full speed on both. For color at full speed, choose a NeXTstation Color or NeXTstation Turbo Color: 4096 colors on the same 1120x832 display.

## ROMs and NeXTSTEP

NeXT's ROMs and NeXTSTEP are copyrighted and not included. Copy your ROMs
into the card's `roms` folder: a 64K one for the NeXT Computer (ROM 1.x),
and 128K ones for the 68040 machines (ROM 2.x) and the Turbos (ROM 3.x).
Disk images go in `disks`. See [docs/ROMS.txt](docs/ROMS.txt).

## Supported hardware

The **Raspberry Pi 4 Model B and Pi 400** (`previously-pi4.img`, 64-bit) and
the **Raspberry Pi 5, Pi 500 and Pi 500+** (`previously-pi5.img`, 64-bit). The
NeXT's 68030 and 68040 are emulated with their MMUs, which takes a fast
core. See [docs/PI4.md](docs/PI4.md) and [docs/PI5.md](docs/PI5.md).

## Getting started

1. Format an SD card as FAT32.
2. Copy the contents of a release zip (or of `build/card/` after building)
   to the root of the card.
3. Copy your ROMs into `roms`, and a NeXTSTEP disk image into `disks`.
4. Boot the Pi with a USB keyboard and mouse connected. The NeXT tests itself and stops at its ROM monitor (`NeXT>`). Press **F12**, open *Disks...* with SCSI Disk 0 chosen, press *Insert Disk...*, choose yours and press *Insert*, then close the menu with **F12**: the NeXT starts again, from it.

## Keys

| Key                      | Does                                              |
|--------------------------|---------------------------------------------------|
| F12                      | The F12 menu                                      |
| Windows / Command        | Command                                           |
| Alt                      | Alternate                                         |
| F10 or Delete            | The NeXT's Power key                              |
| F5/F6 (End/Home)         | Sound volume down/up                              |
| F1/F2 (Page Down/Up)     | Brightness down/up                                |

See the [User Guide](docs/USER_GUIDE.md) for all the details, including the
options in `cmdline.txt`. All the documents are listed in
[docs/README.md](docs/README.md).

## Building

```
PRVSLY_ROMS=/path/to/your/roms make card
```

runs the tests, builds the kernels for the Pi 4 and 5, stages the SD card files in `build/card/`, and refuses the card where anything it is built from is not committed. `make` alone builds both kernels, and `make pi4` or `make pi5` one. It works on Linux and on macOS on Apple silicon. The desktop simulator's tests need your ROMs (`PRVSLY_ROMS`); without them they are left out. See [docs/BUILDING.md](docs/BUILDING.md).

Previously can also run on the host, in a simulator, for testing and debugging, and
live in a web page: see [docs/SIMULATOR.md](docs/SIMULATOR.md).

## How it fits together

```
boards/raspberry-pi/       The Pi's side of host/: picture, sound, input, display
core/                      Code that knows no hardware, tested on the host
interface/admin-*          The admin, the Pi's web UI: its HTTP server and routes
host/                      What the machine offers the emulator
emulator/previous/         Previous's host functions, its main loop and its front end, the NeXTbus slot's address mapping, the NeXTdimension's i860 on the spare core, the NeXT's display, keyboard, mouse, sound and network
emulator/dimension/        The NeXTdimension's i860 core and the loop that runs it on a core of its own
interface/f12/             The F12 menu, its messages and notifications
interface/nextstep/        Drawing in NeXTSTEP's look, out of the admin's kit
interface/boot/            The boot screen while the NeXT starts
scripts/build/previous_library.mk  Previous and zlib, from their own source lists
third_party/previous       Previous (SVN trunk; scripts/build/fetch_previous.py)
third_party/zlib           zlib (submodule)
third_party/circle-stdlib  Circle and newlib (submodule)
boards/desktop/            The desktop simulator: host/ on the host, for testing
tests/desktop/             The desktop simulator's tests
```

Previous is used unmodified, minus the files Previously must not ship (NeXT's
ROMs, and the NeXTdimension's i860 emulator, whose license does not fit
Previously's, so `emulator/dimension/` has its own): everything
specific to Previously is in its modules (`core/`, `host/`, `emulator/`, `boards/`, `interface/`).
Previous's CPU core is generated when it is built, as in Previous's own
build.

## Licence

Previously is free software under the GNU General Public License version 3;
see [LICENSE](LICENSE). It includes software from other projects under
their own licences (Previous under the GPL version 2 or later, with parts
from WinUAE, Hatari, ARAnyM and SoftFloat; zlib under its own); see
[docs/THIRD_PARTY.md](docs/THIRD_PARTY.md).
