Previously
==========

Previously turns a Raspberry Pi into a NeXT computer. It runs on a Raspberry Pi 4 B, a Pi 5 and a Pi 500. A Pi 400 or a Pi 500+ starts the same kernels, but neither has run Previously yet.


Setting up the card
-------------------

Raspberry Pi Imager writes this card from Previously's card image, with the manifest of a release at https://github.com/phranck/previously-bm/releases. The card names the NeXT system you chose in the Imager. Connect a display over HDMI, a USB keyboard and a USB mouse, and an Ethernet cable unless you gave the Imager Wi-Fi settings, then switch the Pi on.

The first start fetches that system, unpacks its disk into the disks folder and starts the NeXT from it. The screen shows how far it is. Where the roms folder holds no ROM yet, the ROMs that come with the system are copied there. Until the system is on the card, every start is a first start.

NeXT's system ROMs are still under copyright, so the card image holds none. roms/README.txt says which ROM fits which NeXT, should you copy your own into the roms folder. Without a disk to start from, the NeXT stays in its ROM monitor and shows the "NeXT>" prompt.

To run another disk image, copy it into the disks folder. Press F12 to open the Control Board, open Disks..., choose SCSI Disk 0 and pick your image with Insert Disk.... When you close the menu with F12, the NeXT starts again from that disk. New Blank Disk... in the same place creates an empty disk image to install NeXTSTEP on.


Keys
----

  F12                        opens and closes the Control Board
  Windows                    Command
  Alt                        Alternate
  F10 or Delete              the NeXT's power key
  F5 and F6, End and Home    sound volume down and up
  F1 and F2, PgDn and PgUp   brightness down and up


Network
-------

The Control Board's Network... panel connects the Pi over Ethernet or Wi-Fi. The choice takes effect when Previously restarts. network=ethernet or network=wifi in cmdline.txt sets the same. For Wi-Fi, the panel lists the networks it finds, or wpa_supplicant.conf in the card's root names one, as wpa_supplicant.conf.example shows.

Once the Pi has an address, a notification at the top right of the screen shows where its web admin answers. Open that address in a browser to change the settings, manage the disk images and control the machine.

The NeXT's own Ethernet port reaches the network through the Pi. Ethernet Connected in the Control Board's Machine... panel plugs its cable in.


Switching off
-------------

Power Off in the Control Board shuts NeXTSTEP down and then switches the Pi off. If the power goes while NeXTSTEP still runs, its disk stays marked as in use, and NeXTSTEP checks the whole disk at the next start, as a real NeXT does.


Settings and licenses
---------------------

Previously reads its settings from cmdline.txt and from previously.cfg, which the Control Board and the web admin write. guide.md beside this file is Previously's guide and describes every setting.

Previously is free software under the GNU General Public License version 3, in LICENSE.txt, and its source is at https://github.com/phranck/previously-bm. The licenses folder holds the licenses of the software by others inside Previously, such as Previous and zlib. LICENCE.broadcom, COPYING.linux and the firmware folder hold those of the Raspberry Pi's firmware and the Wi-Fi firmware.
