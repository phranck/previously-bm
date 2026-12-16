# Installing Previously

## What you need

- For microSD, a Raspberry Pi 4 Model B, Pi 5 or Pi 500 and a card of at least 4 GB. The Pi 400 and Pi 500+ remain untested.
- For eMMC, a [Compute Module 4](#compute-module-4) on a Waveshare CM4-IO-BASE-B Rev4 or CM4-DUAL-ETH-BASE.
- An HDMI display. Previously runs it in its own preferred mode and fits the NeXT's 1120x832 picture to it.
- A USB keyboard and a USB mouse.

## Compute Module 4

For a new eMMC installation, choose **Raspberry Pi 4** in Imager and use the full image from [Previously 0.5.0](https://github.com/phranck/previously-bm/releases/tag/v0.5.0) or later. The updater in 0.4.1 and earlier installs only the kernel and leaves out the USB host setting needed for the keyboard and mouse.

Back up the eMMC before writing. Follow your carrier’s instructions to expose the eMMC to your computer, select it as the target in Imager, then return the carrier to normal boot mode after writing. See [eMMC storage](emmc.md) for ways to use the remaining space.

## Writing the card

Previously comes as a card image that [Raspberry Pi Imager](https://www.raspberrypi.com/software/) writes, version 2 or later.

1. Install Imager, then download [previously-bm.rpi-imager-manifest](https://github.com/phranck/previously-bm/releases/latest/download/previously-bm.rpi-imager-manifest) and double-click it. Imager offers NeXTSTEP 2.2, 3.0, 3.2 and 3.3, and OPENSTEP 4.0 and 4.2.
2. Choose your Raspberry Pi, then the system you want, then the card. The card image holds that system, its disk and its ROMs, so the Pi needs no network to start it.
3. To use Wi-Fi, give the Imager the network's name and password when it offers to customize the card. Previously reads the Wi-Fi settings, the hostname, the keyboard layout and the user's password. Without Wi-Fi settings Previously uses Ethernet once you turn networking on. The password you give the user there becomes the password of the web admin, which then asks for it from the first visit (see [Networking and the web UI](guide.md#networking-and-the-web-ui)). The user's name is not read. Without a user, the admin shows a claim code on the Pi's screen for its first visit. With a hostname set there, the Pi answers to that name on the network, such as `studio.local`, and without one to `previously.local`. A name has 2 to 30 letters, digits and hyphens, and any other is not taken. The Cockpit types with the keyboard layout chosen there, where it is U.S., U.K., German, Swiss German, French, Italian, Spanish or Swedish, and with U.S. otherwise (the Keyboard & Mouse panel's *Layout* changes it).
4. Let the Imager write the card. It downloads the image, writes it and checks what it wrote against the image's SHA-256.

The 3.5 GiB image holds one FAT32 start partition with Previously and the system disk in `disks`. On an SD card, Previously grows the partition to the end of the card on first start. USB drives keep their existing layout. A Compute Module that starts from eMMC leaves the remaining space available for [eMMC-Memory in the Cockpit](emmc.md).

## First start

Put the card into the Pi, connect the display, the keyboard and the mouse, and switch the Pi on. The NeXT is a NeXTcube Turbo that starts the system you chose from its disk in SCSI Disk 0, with the ROM that fits it from the card's `roms` folder. It needs no network for that. NeXTSTEP 3.3 and OPENSTEP 4.2 then show their Welcome panel, which asks for a language and a keyboard before anything else. To emulate another NeXT, choose it in the Cockpit's *Machine...* panel or in the web admin.

The NeXT tests itself (its memory, the FPU, SCSI and the rest), which takes a few seconds, and then starts from its disk. Press **F12** for the Cockpit: in *Disks...*, with SCSI Disk 0 chosen, *Insert Disk...* puts another disk image in, and once the menu closes the NeXT starts again from it. *Machine...* chooses which NeXT it is. With the card in a computer, where it shows as a drive named `PREVIOUSLY`, you can put your own ROM images into `roms` and your own disk images into any folder, `disks` being the one meant for them. [card/roms.txt](../card/roms.txt) says which ROM fits which NeXT.

The display runs in its own preferred mode, with the NeXT's picture as large as it takes. If you get no picture, see [Troubleshooting](guide.md#troubleshooting) in the guide.

## Networking (optional)

To look after the Pi from a browser, choose Ethernet or Wi-Fi under *Connection* in the Cockpit's *Network...* panel, then *Restart Previously*; a notification at the top right of the screen shows the web UI's address. For Wi-Fi, *Scan* lists the networks in range, and a secure one needs its *Password*. See [Networking and the web UI](guide.md#networking-and-the-web-ui).

## Upgrading

With networking on, the web admin installs a new release. It looks for one on its own once an hour, which Preferences turns off, and it shows when GitHub has a release newer than the one that runs. The admin verifies this board's kernel and the release's boot archive against the same signed list. Legacy releases and unchanged boot files use the ordinary kernel update. On supported SD cards a changed set goes into its own folder for a one-time trial. The old selection stays in place until the trial checks pass. Settings, ROMs and disks stay on the card. See [Networking and the web UI](guide.md#networking-and-the-web-ui).

A card with an `os_prefix` such as `pv000001/a/` uses a managed directory. Leave the selector and the directories together. Copying a kernel to the root will not update that installation.

On a classic card without networking, copy the new files onto the card over the old ones, except for files you have changed: `config.txt` and `cmdline.txt` if you edited them. A `config.txt` you keep must still have exactly one prefix line, `os_prefix=kernel/` or `#os_prefix=kernel`, as the release's has, and the `kernel` folder must hold the device trees from the root. Without them the admin installs no kernel, and nothing on the card converts it for you. The prefix line decides which kernel starts. While it reads `os_prefix=kernel/`, the firmware starts the kernel in `kernel` and starts nothing if that folder has none. While it reads `#os_prefix=kernel`, it starts the kernel in the root. When you copy a new kernel into the root by hand, turn the line off. The release's `config.txt` also has `arm_boost=1` under `[pi4]`, which runs a Pi 4 B of revision 1.4 or 1.5 and a Pi 400 at 1800 MHz rather than 1500 MHz, so add that line to a `config.txt` you keep. The Cockpit's Machine panel turns it off and on again with *ARM at 1800 MHz*. Your settings (`previously.cfg`, `previous.cfg`, `wpa_supplicant.conf`), your ROMs and disk images are not among a release's files and stay as they are. Writing the card image again replaces everything on the card, these included.

A kernel you built yourself (`previously-pi5.img` for a Pi 5, 500 or 500+, `previously-pi4.img` for a Pi 4 or 400) can also be sent to the admin and started with a restart.
