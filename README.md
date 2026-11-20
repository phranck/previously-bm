<div align="center">

[![license](https://img.shields.io/badge/dynamic/json?url=https%3A%2F%2Fgit.layered.work%2Fapi%2Fv1%2Frepos%2Fphranck%2Fpreviously-bm&query=%24.licenses%5B0%5D&label=license&style=flat&color=b266e6)](LICENSE)
[![last commit](https://img.shields.io/gitea/last-commit/phranck/previously-bm/main?gitea_url=https%3A%2F%2Fgit.layered.work&label=last%20commit&style=flat&color=6986ff)](https://git.layered.work/phranck/previously-bm/commits/branch/main)
[![issues](https://img.shields.io/gitea/issues/open/phranck/previously-bm?gitea_url=https%3A%2F%2Fgit.layered.work&label=issues&style=flat&color=15c0ea)](https://git.layered.work/phranck/previously-bm/issues)
[![pull requests](https://img.shields.io/gitea/pull-requests/open/phranck/previously-bm?gitea_url=https%3A%2F%2Fgit.layered.work&label=pull%20requests&style=flat&color=00dfc0)](https://git.layered.work/phranck/previously-bm/pulls)
[![languages](https://img.shields.io/gitea/languages/count/phranck/previously-bm?gitea_url=https%3A%2F%2Fgit.layered.work&label=languages&style=flat&color=70e55a)](https://git.layered.work/phranck/previously-bm)
[![stars](https://img.shields.io/gitea/stars/phranck/previously-bm?gitea_url=https%3A%2F%2Fgit.layered.work&label=stars&style=flat&color=c2e74f)](https://git.layered.work/phranck/previously-bm)
[![forks](https://img.shields.io/gitea/forks/phranck/previously-bm?gitea_url=https%3A%2F%2Fgit.layered.work&label=forks&style=flat&color=f6c24c)](https://git.layered.work/phranck/previously-bm/forks)

<img src="https://previous.li/site/shots/readme-hero.png" alt="A gray circuit board and the NeXT cube rushing at each other, each trailing a smear, with a pressed Merge button and the cursor that pressed it between them, over the name Previously and the line about a Raspberry Pi that boots directly into NeXTSTEP." width="860">

</div>

# Previously

Previously emulates NeXT's computers, the NeXT Computer, the NeXTcube and the NeXTstation, directly on a Raspberry Pi 4 or 5, with no operating system underneath. The NeXT inside is [Previous](https://previous.alternative-system.com/), the NeXT emulator by Andreas Grabher, Simon Schubiger and Gilles Fétis.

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

The installation is not ready yet. It will take a single step, as it does for the [Linux version of Previously](https://github.com/phranck/previously).

## ROMs and NeXTSTEP

Previously includes neither NeXT's system ROMs nor NeXTSTEP, because both are still under copyright, so you bring your own. [card/roms.txt](card/roms.txt) says which ROM fits which machine.

## Documentation

The [guide](docs/guide.md) describes everything Previously does, from the F12 menu to the network. [docs/index.md](docs/index.md) lists every document, among them [building and testing](docs/building-and-testing.md), the [desktop simulator](docs/desktop-simulator.md) and the [acknowledgments](docs/acknowledgments.md) of the projects Previously holds code from or learned from.

## License

Previously is free software under the GNU General Public License version 3, in [LICENSE](LICENSE). It includes software from other projects under their own licenses, such as Previous under the GPL version 2 or later, with parts from WinUAE, Hatari, ARAnyM and SoftFloat, and zlib under the zlib license. [docs/acknowledgments.md](docs/acknowledgments.md) lists all of them.
