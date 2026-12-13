# Third-Party Software

Previously incorporates software and other materials from third-party projects. Third-party components remain subject to their respective copyright and license terms.

The original copyright, license, and attribution notices supplied with these components are retained with their source where applicable. The notices and licenses for code Previously adapts from other projects are in [`card/licenses/`](../card/licenses/), which becomes the `licenses` folder of the SD card.

## Previous

Previously incorporates [Previous](https://previous.nextcommunity.net/), the NeXT emulator by the Previous team (Andreas Grabher, Simon Schubiger and Gilles Fétis), based on the Atari ST emulator Hatari, under the GNU General Public License version 2 or (at your option) any later version. The version used is its Subversion trunk at the revision `scripts/build/previous.json` pins (r1864, after Previous 4.5), from `https://svn.code.sf.net/p/previous/code/trunk`; Previous has no official git repository, so it is kept in this repository as files, not as a submodule (`scripts/build/fetch_previous.py`).

Previous's 68030 and 68040 CPU core comes from WinUAE and UAE; its DSP56001 emulation from ARAnyM and Hatari (GPL version 2 or later); its floating point emulation from QEMU and the SoftFloat package (under its own notice, in `src/softfloat/`). Previously's front end (`emulator/previous/` and the Cockpit in `interface/`) has the same functions as Previous's SDL front end (`src/gui-sdl/`).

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

## LZMA SDK

The admin unpacks the disk systems' 7z archives with the LZMA decoder of the [LZMA SDK](https://www.7-zip.org/sdk.html) 26.06 by Igor Pavlov. `LzmaDec.c` and the four headers it needs are kept unchanged in [`third_party/lzma-sdk/`](../third_party/lzma-sdk/), whose README names the archive they come from and its digest. The LZMA SDK is in the public domain, and its notice is in [`card/licenses/lzma-sdk.txt`](../card/licenses/lzma-sdk.txt).

## yescrypt

The admin checks a password set in Raspberry Pi Imager against the yescrypt line the Imager wrote, with [yescrypt](https://www.openwall.com/yescrypt/) 1.1.0 by Alexander Peslyak (Solar Designer), which builds on scrypt and SHA-256 code by Colin Percival. Its files are kept unchanged in [`third_party/yescrypt/`](../third_party/yescrypt/), whose README names the archive they come from and its digest, and [patches/README.md](../patches/README.md) describes the one patch a build applies to a copy. yescrypt is under the BSD 2-clause license, and its notices are in [`card/licenses/yescrypt.txt`](../card/licenses/yescrypt.txt).

## TeX Gyre Heros

The menu's text is set in [TeX Gyre Heros](https://www.gust.org.pl/projects/e-foundry/tex-gyre/heros) 2.004, Regular and Bold, by GUST e-foundry (B. Jackowski and J. M. Nowacki), based on URW Nimbus Sans L, under the GUST Font License. The build takes the two OpenType files the admin ships, unchanged from GUST's release, out of `admin/web/fonts/`, and the kernels carry them. The license is in [`card/licenses/GUST-FONT-LICENSE.txt`](../card/licenses/GUST-FONT-LICENSE.txt).

## circle-stdlib

Previously uses the [circle-stdlib project](https://github.com/smuehlst/circle-stdlib), v21, which includes [Circle](https://github.com/rsta2/circle) by Rene Stange and the newlib C library.

See [`third_party/circle-stdlib/`](https://github.com/smuehlst/circle-stdlib/tree/v21) for the version used by Previously and its accompanying copyright and license information. newlib's notices are in [`card/licenses/newlib.txt`](../card/licenses/newlib.txt) and [`card/licenses/libgloss.txt`](../card/licenses/libgloss.txt).

## Mbed TLS

The admin's connections to the hosts it fetches disk systems and software from use [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) 2.28.10, the version circle-stdlib v21 pins in its `libs/mbedtls` submodule, with circle-stdlib's `circle-mbedtls` modules that tie it to Circle. It is under the Apache License 2.0 or the GNU General Public License version 2 or later, as its `LICENSE` offers, and that file is in [`card/licenses/mbedtls.txt`](../card/licenses/mbedtls.txt).

## Mozilla's Root Certificates

The kernels trust the root certificates of Mozilla's CA program for those connections, in the form curl publishes them at [curl.se/docs/caextract.html](https://curl.se/docs/caextract.html). They are kept unchanged as [`third_party/ca-certificates/cacert.pem`](../third_party/ca-certificates/), whose README names the version, under the Mozilla Public License 2.0, which is in [`card/licenses/MPL-2.0.txt`](../card/licenses/MPL-2.0.txt).

## GCC Runtime

Previously links runtime code from the [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) 15.2.rel1 (GCC), under the GNU General Public License version 3 with the GCC Runtime Library Exception 3.1. The toolchain's GCC license section is in [`card/licenses/GCC-Runtime.txt`](../card/licenses/GCC-Runtime.txt).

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

## Inspiration

These bare metal emulators for the Raspberry Pi showed that an emulator can run on the Pi without an operating system underneath, and Previously follows their example. It uses none of their code.

- [BMNeXT](https://github.com/jhonnaker1/bmnext) by Jamie Honnaker, for the NeXT computers with Previous, which inspired Previously on bare metal
- [BMC64](https://github.com/randyrossi/bmc64) by Randy Rossi, for the Commodore 64
- [BMA800XL](https://github.com/aminch/bma800xl) by Adam Minchinton, for the Atari 800XL
- [BMCoco](https://github.com/jhonnaker1/bmcoco) by Jamie Honnaker, for the Tandy Color Computer
- [BMApple2](https://github.com/jhonnaker1/bmapple2) by Jamie Honnaker, for the Apple II
- [BMAtariST](https://github.com/jhonnaker1/bmatarist) by Jamie Honnaker, for the Atari ST
- [BMRetroSys](https://github.com/drunkeneye/BMRetroSys), a collection for the Raspberry Pi 4 and 5 that includes Hatari, and a guide to the pitfalls of running an emulator built like Hatari on Circle, such as restarting the CPU core after a reset and what newlib lacks

## Other Third-Party Components

Additional third-party components and supporting materials may be present in the Previously source tree. Where such material is accompanied by its own copyright, license, or attribution notices, those notices and terms continue to apply.
