# Third-Party Software

Previously incorporates software and other materials from third-party projects. Third-party components remain subject to their respective copyright and license terms.

The original copyright, license, and attribution notices supplied with these components are retained with their source where applicable. The notices and licenses for code Previously adapts from other projects are in [`card/licenses/`](../card/licenses/), which becomes the `licenses` folder of the SD card.

## Previous

Previously incorporates [Previous](https://previous.alternative-system.com/), the NeXT emulator by the Previous team (Andreas Grabher, Simon Schubiger and Gilles Fétis), based on the Atari ST emulator Hatari, under the GNU General Public License version 2 or (at your option) any later version. The version used is its Subversion trunk at the revision `scripts/build/previous.json` pins (r1858, Previous 4.5), from `https://svn.code.sf.net/p/previous/code/trunk`; Previous has no official git repository, so it is kept in this repository as files, not as a submodule (`scripts/build/fetch_previous.py`).

Previous's 68030 and 68040 CPU core comes from WinUAE and UAE; its DSP56001 emulation from ARAnyM and Hatari (GPL version 2 or later); its floating point emulation from QEMU and the SoftFloat package (under its own notice, in `src/softfloat/`). Previously's front end (`emulator/previous/` and the F12 menu in `interface/`) has the same functions as Previous's SDL front end (`src/gui-sdl/`).

Left out of `third_party/previous` (and so of Previously):

- NeXT's ROM images and a ROM disassembly, which Previous's trunk includes (`src/*.BIN`, `src/ROMV66-0001E-02588.ASM`): they are NeXT's (now Apple's) copyright. Users supply their own system ROMs. The NeXTdimension ROM is included separately in `card/roms/ND_step1_v43.BIN` from Previous 4.5 (r1858), with its size and SHA-256 pinned. The web admin reports that provenance and installs the same image on existing cards.
- The NeXTdimension's Intel i860 emulator (`src/dimension/i860*`), by Jason Eckhardt. Previous's copy still carries the old MAME license (non-commercial use), which is not compatible with the GPL. Previously uses MAME's BSD 3-clause decoder from commit `5cfcb7fec6ce311c08f18edc18cee5e6db1b9774` in `third_party/mame-i860/` and implements the NeXTdimension-specific execution and bus behavior separately. Previous's `NextBus.cpp` and six other NeXTdimension board files are built under the GPL. Their SDL display holder is replaced locally. MAME's notice is in [`card/licenses/mame-i860.txt`](../card/licenses/mame-i860.txt).
- Blank disk images (`disks/`).

The NeXT's network is Previous's SLiRP (`src/slirp/`: Danny Gasparovski's SLiRP, under its own BSD-style license, with 4.4BSD code from the University of California under the BSD license, and QEMU's BOOTP and TFTP servers, by Fabrice Bellard and Magnus Damm, under the MIT license) and Previous's own NFS, NetInfo, portmap, bootparam and DNS servers (`src/slirp/rpc/`, by Simon Schubiger and Andreas Grabher, under the MIT license). Their notices are in [`card/licenses/slirp.txt`](../card/licenses/slirp.txt).

Its notice is in [`card/licenses/previous.txt`](../card/licenses/previous.txt) and the GNU General Public License version 2 in [`card/licenses/GPL-2.0.txt`](../card/licenses/GPL-2.0.txt).

## zlib

Previously incorporates [zlib](https://zlib.net/) 1.3.2 (the `third_party/zlib` submodule), for gzipped disk images and for the pictures of the screen the HTTP admin writes as PNG files, under the zlib license. Its notice is in [`card/licenses/zlib.txt`](../card/licenses/zlib.txt).

## stb_truetype

The menu's text is drawn by [stb_truetype](https://github.com/nothings/stb) v1.26 by Sean Barrett, from the stb repository's commit `003501f6d7a8668ce8b6d875e34dd97ad0d5d5b5`, kept unchanged as `third_party/stb/stb_truetype.h`, under the MIT license or in the public domain, as its notice offers. Its notice is in [`card/licenses/stb_truetype.txt`](../card/licenses/stb_truetype.txt).

## TeX Gyre Heros

The menu's text is set in [TeX Gyre Heros](https://www.gust.org.pl/projects/e-foundry/tex-gyre/heros) 2.004, Regular and Bold, by GUST e-foundry (B. Jackowski and J. M. Nowacki), based on URW Nimbus Sans L, under the GUST Font License. The build takes the two OpenType files the admin ships, unchanged from GUST's release, out of `admin/web/fonts/`, and the kernels carry them. The license is in [`card/licenses/GUST-FONT-LICENSE.txt`](../card/licenses/GUST-FONT-LICENSE.txt).

## BMAtariST

Previously is based on [BMAtariST](https://github.com/jhonnaker1/bmatarist), the bare metal Atari ST emulator for the Raspberry Pi, under the GNU General Public License version 3. Its kernel, display, sound, network, web UI, menu and test harness code is used here.

## BMApple2

BMAtariST, and so Previously, is based on [BMApple2](https://github.com/jhonnaker1/bmapple2), the bare metal Apple II emulator for the Raspberry Pi, under the GNU General Public License version 3.

## BMCoco

BMApple2, and so Previously, is based on [BMCoco](https://github.com/jhonnaker1/bmcoco), the bare metal Tandy Color Computer emulator for the Raspberry Pi, under the GNU General Public License version 3. Its kernel, display, sound, network, web UI, menu and test harness code is used here.

## BMA800XL

BMCoco, and so Previously, is a fork of [BMA800XL](https://github.com/aminch/bma800xl), the bare metal Atari 800XL emulator for the Raspberry Pi, under the GNU General Public License version 3. Its kernel, display, sound, network and web UI code is used here, including its Raspberry Pi 4 and Pi 5 display, sound and GPU drivers, merged up to BMA800XL 1.4.2.

## circle-stdlib

Previously uses the [circle-stdlib project](https://github.com/smuehlst/circle-stdlib), v21, which includes [Circle](https://github.com/rsta2/circle) by Rene Stange and the newlib C library.

See [`third_party/circle-stdlib/`](https://github.com/smuehlst/circle-stdlib/tree/v21) for the version used by Previously and its accompanying copyright and license information. newlib's notices are in [`card/licenses/newlib.txt`](../card/licenses/newlib.txt) and [`card/licenses/libgloss.txt`](../card/licenses/libgloss.txt).

## GCC Runtime

Previously links runtime code from the [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) 15.2.rel1 (GCC), under the GNU General Public License version 3 with the GCC Runtime Library Exception 3.1. The toolchain's GCC license section is in [`card/licenses/GCC-Runtime.txt`](../card/licenses/GCC-Runtime.txt).

## BMC64

Previously incorporates source code from the [BMC64 project](https://github.com/randyrossi/bmc64) by Randy Rossi and contributors.

See [BMC64](https://github.com/randyrossi/bmc64) for its source and its accompanying copyright and license information.

BMC64-derived files retain their original license and attribution notices. For files licensed under Apache-2.0, see [the included license](../card/licenses/Apache-2.0.txt); modifications are identified in their headers.

## Raspberry Pi Firmware

Previously includes the Raspberry Pi 4's boot firmware (`start4.elf` and `fixup4.dat`; the Pi 5's is in its EEPROM) and the Raspberry Pi 4 and Pi 5 device trees from the [Raspberry Pi firmware repository](https://github.com/raspberrypi/firmware).

Their licenses are next to them on the SD card, which gets them at the commit [`scripts/build/firmware.json`](../scripts/build/firmware.json) names: `LICENCE.broadcom` for the firmware and `COPYING.linux` for the device trees. See the [Raspberry Pi firmware repository](https://github.com/raspberrypi/firmware/tree/master/boot) for more.

## Linux

The Raspberry Pi 4 and Pi 5 display implementation ([`boards/raspberry-pi/display/pi4/`](../boards/raspberry-pi/display/pi4/), [`boards/raspberry-pi/display/pi5/`](../boards/raspberry-pi/display/pi5/) and the HDMI sound in [`boards/raspberry-pi/sound/`](../boards/raspberry-pi/sound/)) was independently written using hardware information documented in the Linux vc4 driver (`rpi-6.18.y`). No code from that driver was copied or incorporated.

## Circle ARM stub

For the Raspberry Pi 4, Previously includes `armstub8-rpi4.bin`, built from [Circle's `boot/armstub`](https://github.com/rsta2/circle/tree/master/boot/armstub) source, under Circle's [GNU General Public License version 3](https://github.com/rsta2/circle/blob/master/COPYING).

## Wi-Fi Firmware

Previously includes the firmware for the Raspberry Pi's wireless chip from the [RPi-Distro firmware-nonfree repository](https://github.com/RPi-Distro/firmware-nonfree), which the build downloads.

The Broadcom, Cypress and Synaptics licenses that come with it lie beside it in the card's `firmware/` folder.

On the Pi 5, Circle looks for the firmware under the names `brcmfmac43455-sdio.raspberrypi,5-model-b.*`. Those files are copies of the `brcmfmac43455-sdio.*` files, under the same Cypress license.

## BMRetroSys

[BMRetroSys](https://github.com/drunkeneye/BMRetroSys), a collection of bare metal emulators for the Raspberry Pi 4 and 5 that includes Hatari, served through BMAtariST as a reference for the pitfalls of running an emulator built like Hatari on Circle, such as restarting the CPU core after a reset and what newlib lacks. Previously uses none of its code.

## Other Third-Party Components

Additional third-party components and supporting materials may be present in the Previously source tree. Where such material is accompanied by its own copyright, license, or attribution notices, those notices and terms continue to apply.
