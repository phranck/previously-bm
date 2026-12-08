# Installing Previously

## What you need

- A Raspberry Pi 4 Model B, a Raspberry Pi 5 or a Pi 500. Emulating the NeXT's 68030 and 68040 with their MMUs needs the speed of one of these boards. A Pi 400 or a Pi 500+ starts the same kernels, but neither has run Previously yet.
- A microSD card. Previously itself needs only a few MB, and a NeXTSTEP disk image usually takes 400 MB to 2 GB.
- An HDMI display. Previously runs it in its own preferred mode and fits the NeXT's 1120x832 picture to it.
- A USB keyboard and a USB mouse.
- The ROMs of your NeXT. They are still under copyright, so Previously cannot include them, and [card/roms.txt](../card/roms.txt) says which ones you need. To get further than the ROM monitor, you also need a disk image with NeXTSTEP or OPENSTEP installed.

## Writing the card

Previously comes as a card image that [Raspberry Pi Imager](https://www.raspberrypi.com/software/) writes, version 2 or later.

1. Download [previously-bm.rpi-imager-manifest](https://github.com/phranck/previously-bm/releases/latest/download/previously-bm.rpi-imager-manifest) from the newest release and double-click it. The Imager opens with Previously as the only system on offer.
2. Choose your Raspberry Pi, then *Previously*, then the card, and let the Imager write it. It downloads the image, writes it and checks what it wrote against the image's SHA-256. It asks nothing about a hostname, a user or Wi-Fi, because Previously reads none of that from the card.
3. Take the card out and put it back in. Your computer shows it as a drive named `PREVIOUSLY`.
4. Put your ROM images into `roms`.
5. Put your disk images on the card. They can go into any folder, and `disks` is the one meant for them.

The card holds one FAT32 partition. The Imager writes it 3.5 GB long, with about 3.1 GB of it free, so a card of 4 GB is enough. On its first start, Previously grows the partition to the end of the card, so on a larger card the rest of the card is room for disk images too. Previously itself takes a few MB. Disk images that need more room than the card has free before the first start go onto it after the first start.

## First start

The NeXT tests itself (its memory, the FPU, SCSI and the rest), which takes a few seconds, and then starts from its disk, or stops at the ROM monitor (`NeXT>`) when there is none. Press **F12** for the F12 menu: in *Disks...*, with SCSI Disk 0 chosen, *Insert Disk...* puts a disk image in, and once the menu closes the NeXT starts again from it. *Machine...* chooses which NeXT it is.

The display runs in its own preferred mode, with the NeXT's picture as large as it takes. If you get no picture, see [Troubleshooting](guide.md#troubleshooting) in the guide.

## Networking (optional)

To look after the Pi from a browser, choose Ethernet or Wi-Fi under *Connection* in the F12 menu's *Network...* panel, then *Restart Previously*; a notification at the top right of the screen shows the web UI's address. For Wi-Fi, *Scan* lists the networks in range, and a secure one needs its *Password*. See [Networking and the web UI](guide.md#networking-and-the-web-ui).

## Upgrading

Copy the new files onto the card over the old ones, except for files you have changed: `config.txt` and `cmdline.txt` if you edited them. A `config.txt` you keep must still have exactly one prefix line, `os_prefix=kernel/` or `#os_prefix=kernel`, as the release's has, and the `kernel` folder must hold the device trees from the root. Without them the admin installs no kernel, and nothing on the card converts it for you. The prefix line decides which kernel starts. While it reads `os_prefix=kernel/`, the firmware starts the kernel in `kernel` and starts nothing if that folder has none. While it reads `#os_prefix=kernel`, it starts the kernel in the root. When you copy a new kernel into the root by hand, turn the line off. The release's `config.txt` also has `arm_boost=1` under `[pi4]`, which runs a Pi 4 B of revision 1.4 or 1.5 and a Pi 400 at 1800 MHz rather than 1500 MHz, so add that line to a `config.txt` you keep. The F12 menu's Machine panel turns it off and on again with *ARM at 1800 MHz*. Your settings (`previously.cfg`, `previous.cfg`, `wpa_supplicant.conf`), your ROMs and disk images are not among a release's files and stay as they are. Writing the card image again replaces everything on the card, these included.

With networking on, the new kernel (`previously-pi5.img` for a Pi 5, 500 or 500+, `previously-pi4.img` for a Pi 4 or 400) can also be installed through the admin and started with a restart (see [Networking and the web UI](guide.md#networking-and-the-web-ui)). Updates that change other files, such as the Pi firmware in the root or in `firmware/`, need the card in a computer.
