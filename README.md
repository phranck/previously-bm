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

Previously runs NeXTSTEP and OPENSTEP directly on a Raspberry Pi, without a host operating system. It emulates the NeXT Computer, NeXTcube and NeXTstation using [Previous](https://previous.nextcommunity.net/) by Andreas Grabher, Simon Schubiger and Gilles Fétis. Jamie Honnaker’s [BMNeXT](https://github.com/jhonnaker1/bmnext) inspired this bare-metal port.

## Hardware

- **microSD** · [Tested on Raspberry Pi 4 Model B, Pi 5 and Pi 500](https://github.com/phranck/previously-bm/issues/797).
- **eMMC** · A Compute Module 4 [reached the NeXTSTEP Workspace](https://github.com/phranck/previously-bm/issues/880) on both the Waveshare CM4-IO-BASE-B Rev4 and CM4-DUAL-ETH-BASE.

The Pi 400 and Pi 500+ remain untested. The Pi 3 and earlier models are unsupported.

## First boot from microSD

1. Install [Raspberry Pi Imager](https://www.raspberrypi.com/software/) 2 or later and open the [Previously manifest](https://github.com/phranck/previously-bm/releases/latest/download/previously-bm.rpi-imager-manifest).
2. Choose your Pi and a NeXTSTEP or OPENSTEP version. Write the image to a spare microSD card of at least 4 GB. **This erases the card.**
3. Insert the card, connect an HDMI display, USB keyboard and mouse, and power on. The default NeXTcube Turbo boots offline. Press **F12** to open the Cockpit.

## Documentation

- [Installation and upgrades](docs/getting-started.md) · [Compute Module 4 setup](docs/getting-started.md#compute-module-4)
- [User guide](docs/guide.md) · [ROMs and disk images](card/roms.txt)
- [Building and testing](docs/building-and-testing.md) · [Desktop simulator](docs/desktop-simulator.md) · [Documentation index](docs/index.md)

## License

Previously is free software under the GNU General Public License version 3, in [LICENSE](LICENSE). It includes software from other projects under their own licenses, such as Previous under the GPL version 2 or later, with parts from WinUAE, Hatari, ARAnyM and SoftFloat, and zlib under the zlib license. [docs/acknowledgments.md](docs/acknowledgments.md) lists all of them.
