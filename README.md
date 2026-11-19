# Previously

Previously emulates NeXT's computers, the NeXT Computer, the NeXTcube and the NeXTstation, directly on a Raspberry Pi 4 or 5, with no operating system underneath. The NeXT inside is [Previous](https://previous.alternative-system.com/), the NeXT emulator by Andreas Grabher, Simon Schubiger and Gilles Fétis.

Previously comes from a family of bare metal emulators for the Raspberry Pi: [BMC64](https://github.com/randyrossi/bmc64) for the Commodore 64, [BMA800XL](https://github.com/aminch/bma800xl) for the Atari 800XL, [BMCoco](https://github.com/jhonnaker1/bmcoco) for the Tandy Color Computer, [BMApple2](https://github.com/jhonnaker1/bmapple2) for the Apple II, and [BMAtariST](https://github.com/jhonnaker1/bmatarist) for the Atari ST, which Previously started from. The [acknowledgments](docs/acknowledgments.md) say what Previously owes to each of them and to the other open source projects it builds on. Previously would not exist without their authors and contributors, and thanks them all.

**Status: early.** Previously boots the NeXT's ROMs and NeXTSTEP 3.3 on a Raspberry Pi 4, a Pi 5 and a Pi 500, and in the desktop simulator (`boards/desktop/`). How fast NeXTSTEP runs on each Pi is in the guide's [Speed on the Pis](docs/guide.md#speed-on-the-pis).

- Emulates the NeXT Computer (68030), NeXTcube, NeXTcube Turbo, NeXTstation, NeXTstation Turbo, NeXTstation Color and NeXTstation Turbo Color, chosen in the F12 menu
- SCSI hard disk, CD-ROM and floppy images, optical (MO) disks and the floppy drive, as Previous has them
- The MegaPixel Display's 1120x832, in four grays or 4096 colors, in the display's own mode with square pixels
- USB keyboards (keys go to the NeXT by where they are) and mice
- The NeXT's own network (the F12 menu's Machine panel, Ethernet Connected), through the Pi's Ethernet or Wi-Fi: NeXTSTEP gets its address by itself, reaches what the Pi does and sets its clock from the Pi's
- The power button and the F12 menu's Power Off shut NeXTSTEP down first and then switch the Pi off; switching the Pi off without that makes NeXTSTEP check its disk at the next start, as a real NeXT does
- The F12 menu, in NeXTSTEP's look, for the disks (blank ones too), the machine, its ROM and memory, what it starts from, the keyboard and the mouse, the display and the boot screen, sound and network, with messages when the NeXT stops and notifications over its picture
- Optional Ethernet or Wi-Fi with the admin, a web UI on port 8810 (8080 where 8810 cannot be listened on) behind a password: the settings, the disks, the machine, pictures of the screen, a new kernel and a restart, from a browser. The F12 menu's Network panel switches it on and off.

Not emulated (yet): sound input. The NeXTdimension, the NeXTcube's 32-bit color graphics board with its own Intel i860, is emulated on a NeXT Computer or NeXTcube: switch it on in the F12 menu's Machine panel. On the Pi its i860 runs on a core of its own, beside the one the NeXT's CPU runs on, and how fast NeXTSTEP runs with it is in the guide's [Speed on the Pis](docs/guide.md#speed-on-the-pis). For color without the board, choose a NeXTstation Color or NeXTstation Turbo Color: 4096 colors on the same 1120x832 display.

## ROMs and NeXTSTEP

Previously includes neither NeXT's system ROMs nor NeXTSTEP, because both are still under copyright. Your own ROM images go into the card's `roms` folder: a 64K ROM of version 0.8 to 1.2 for the NeXT Computer, a 128K ROM of version 2 for the 68040 machines, and one of version 3 for the Turbos. Disk images go into `disks`. [card/roms.txt](card/roms.txt) says which ROM fits which machine.

## Supported hardware

Previously runs on the **Raspberry Pi 4 Model B** with `previously-pi4.img`, and on the **Raspberry Pi 5** and the **Pi 500** with `previously-pi5.img`, both 64-bit kernels. The Pi 400 starts the Pi 4's kernel and the Pi 500+ the Pi 5's, but neither has run Previously yet. The NeXT's 68030 and 68040 are emulated with their MMUs, which takes a fast core. See [docs/raspberry-pi-4.md](docs/raspberry-pi-4.md) and [docs/raspberry-pi-5.md](docs/raspberry-pi-5.md).

## Getting started

1. Format an SD card as FAT32.
2. Copy the contents of a release zip (or of `build/card/` after building) to the root of the card.
3. Copy your ROMs into `roms`, and a NeXTSTEP disk image into `disks`.
4. Boot the Pi with a USB keyboard and mouse connected. The NeXT tests itself and stops at its ROM monitor (`NeXT>`). Press **F12**, open *Disks...* with SCSI Disk 0 chosen, press *Insert Disk...*, choose yours and press *Insert*, then close the menu with **F12**: the NeXT starts again, from it.

**F12** opens and closes the F12 menu. The Windows key is the NeXT's Command key and Alt its Alternate key, and the guide's [Keyboard and mouse](docs/guide.md#keyboard-and-mouse) lists the NeXT's other keys. The [guide](docs/guide.md), which the card carries as `guide.md`, describes everything else, including the options in `cmdline.txt`, and [docs/index.md](docs/index.md) lists all the documents.

## Building

```bash
PRVSLY_ROMS=/path/to/your/roms make card
```

runs the tests, builds the kernels for the Pi 4 and 5, stages the SD card files in `build/card/`, and refuses the card where anything it is built from is not committed. `make` alone builds both kernels, and `make pi4` or `make pi5` one. It works on Linux and on macOS on Apple silicon. The desktop simulator's tests need your ROMs (`PRVSLY_ROMS`); without them they are left out. See [docs/building-and-testing.md](docs/building-and-testing.md).

Previously also runs on the host in a simulator, for testing and debugging, and live in a web page, as [docs/desktop-simulator.md](docs/desktop-simulator.md) describes.

## How it fits together

```text
boards/raspberry-pi/       The Pi's side of host/: picture, sound, input, display
core/                      Code that knows no hardware, tested on the host
interface/admin-*          The admin, the Pi's web UI: its HTTP server and routes
host/                      What the machine offers the emulator
emulator/previous/         Previous's host functions, its main loop and its front end, the NeXTdimension's i860 on the spare core, the NeXT's display, keyboard, mouse, sound and network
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

Previous's source in `third_party/previous` stays as `scripts/build/fetch_previous.py` exports it, without the files Previously must not ship. Those are NeXT's ROMs and the NeXTdimension's i860 emulator, whose license does not fit Previously's, so `emulator/dimension/` has an i860 of its own. The build applies the patches in `patches/previous/` to copies of the files they change, and [patches/README.md](patches/README.md) says what each patch does. Everything else that is specific to Previously lives in its own modules (`core/`, `host/`, `emulator/`, `boards/`, `interface/`). Previous's CPU core is generated during the build, as in Previous's own build.

## License

Previously is free software under the GNU General Public License version 3, in [LICENSE](LICENSE). It includes software from other projects under their own licenses, such as Previous under the GPL version 2 or later, with parts from WinUAE, Hatari, ARAnyM and SoftFloat, and zlib under the zlib license. [docs/acknowledgments.md](docs/acknowledgments.md) lists all of them.
