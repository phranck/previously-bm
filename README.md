<div align="center">

[![license](https://img.shields.io/github/license/phranck/previously-bm?label=license&style=flat&color=b266e6)](LICENSE)
[![last commit](https://img.shields.io/github/last-commit/phranck/previously-bm/main?label=last%20commit&style=flat&color=6986ff)](https://github.com/phranck/previously-bm/commits/main)
[![issues](https://img.shields.io/github/issues/phranck/previously-bm?label=issues&style=flat&color=15c0ea)](https://github.com/phranck/previously-bm/issues)
[![pull requests](https://img.shields.io/github/issues-pr/phranck/previously-bm?label=pull%20requests&style=flat&color=00dfc0)](https://github.com/phranck/previously-bm/pulls)
[![languages](https://img.shields.io/github/languages/count/phranck/previously-bm?label=languages&style=flat&color=70e55a)](https://github.com/phranck/previously-bm)
[![stars](https://img.shields.io/github/stars/phranck/previously-bm?label=stars&style=flat&color=c2e74f)](https://github.com/phranck/previously-bm)
[![forks](https://img.shields.io/github/forks/phranck/previously-bm?label=forks&style=flat&color=f6c24c)](https://github.com/phranck/previously-bm/forks)

<img src="https://previous.li/site/shots/readme-hero.png" alt="A gray circuit board and the NeXT cube rushing at each other, each trailing a smear, with a pressed Merge button and the cursor that pressed it between them, over the name Previously and the line about a Raspberry Pi that boots directly into NeXTSTEP." width="860">

</div>

# Previously

Previously emulates NeXT's computers, the NeXT Computer, the NeXTcube and the NeXTstation, directly on a Raspberry Pi 4 or 5, with no operating system underneath. The NeXT inside is [Previous](https://previous.nextcommunity.net/), the NeXT emulator by Andreas Grabher, Simon Schubiger and Gilles Fétis.

Previously on bare metal is inspired by [BMNeXT](https://github.com/jhonnaker1/bmnext) by Jamie Honnaker, which runs Previous on the Raspberry Pi without an operating system. Thank you, Jamie, for the inspiration.

## Hardware

Tested:

- Raspberry Pi 4 Model B
- Raspberry Pi 5
- Raspberry Pi 500

Still to be tested:

- Raspberry Pi 400
- Raspberry Pi 500+
- Waveshare CM4-IO-BASE-B with a Raspberry Pi Compute Module 4
- Waveshare CM4-DUAL-ETH-BASE with a Raspberry Pi Compute Module 4

Not supported:

- Raspberry Pi 3 and older. They are far too slow for the NeXT's 68030 and 68040 with their MMUs.

## Installing

On a Mac or on Linux, run this line in a terminal:

```bash
curl -fsSL https://github.com/phranck/previously-bm/releases/latest/download/install.sh | bash
```

It installs [Raspberry Pi Imager](https://www.raspberrypi.com/software/) where it is missing and opens it with Previously on offer. Elsewhere, download [previously-bm.rpi-imager-manifest](https://github.com/phranck/previously-bm/releases/latest/download/previously-bm.rpi-imager-manifest) from the newest release and double-click it. The Imager offers Previously once for each NeXT system, and writes the one you choose onto a card of 4 GB or more. With an Ethernet cable or the Wi-Fi settings you give the Imager, the Pi's first start fetches that system, puts its disk on the card and starts it. [Installing Previously](docs/getting-started.md) describes each step.

## ROMs and NeXTSTEP

The card image includes neither NeXT's system ROMs nor NeXTSTEP, because both are still under copyright. The first start fetches the system you chose, with ROMs for a card that has none. Your own ROMs and disk images can go onto the card as well. [card/roms.txt](card/roms.txt) says which ROM fits which machine.

## Documentation

The [guide](docs/guide.md) describes everything Previously does, from the Cockpit to the network. [docs/index.md](docs/index.md) lists every document, among them [building and testing](docs/building-and-testing.md), the [desktop simulator](docs/desktop-simulator.md) and the [acknowledgments](docs/acknowledgments.md) of the projects Previously holds code from or learned from.

## License

Previously is free software under the GNU General Public License version 3, in [LICENSE](LICENSE). It includes software from other projects under their own licenses, such as Previous under the GPL version 2 or later, with parts from WinUAE, Hatari, ARAnyM and SoftFloat, and zlib under the zlib license. [docs/acknowledgments.md](docs/acknowledgments.md) lists all of them.
