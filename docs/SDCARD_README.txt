Previously - bare metal NeXT emulator for the Raspberry Pi 4 and 5
==============================================================

Copy everything in this folder to the root of a FAT32 SD card and start a
Raspberry Pi 5, 500, 4 or 400 from it, with a USB keyboard and mouse.

The NeXT needs its ROM, which is copyrighted and not included: copy yours
into the roms folder (see roms/ROMS.txt). With no disk to start from, the
NeXT stops at its ROM monitor, the "NeXT>" prompt.

NeXTSTEP: copy a hard disk image with NeXTSTEP (or OPENSTEP) installed to
the disks folder, press F12, open Disks... with SCSI Disk 0 chosen, press
Insert Disk..., choose it and press Insert, and close the menu with F12:
the NeXT starts again, from it. (New Blank Disk... there makes an empty
one, for installing NeXTSTEP on.)

Keys:
  F12               The F12 menu        Windows           Command
  Alt               Alternate           F10 or Delete     Power
  F5/F6, End/Home   Volume down/up      F1/F2, PgDn/PgUp  Brightness

Networking: choose Ethernet or Wi-Fi in the F12 menu's Network... panel and restart Previously (or add network=ethernet or network=wifi to cmdline.txt). A notification at the top right of the screen then shows the web UI's address. Open it in a browser to look after the settings, the disk images and the machine. The NeXT's own Ethernet goes out through the Pi's network: Ethernet Connected in the F12 menu's Machine... panel plugs it in, and "The NeXT's network" in docs/USER_GUIDE.md says what it reaches.

No need to shut down: just switch it off (shutting NeXTSTEP down first
keeps its disk tidy).

Licences: Previously is under the GPL version 3 (LICENSE.txt); the licenses
folder has the notices for other projects' code it includes (Previous,
zlib and the rest), and the firmware folder the Raspberry Pi and Wi-Fi
firmware's licences.

Options are in cmdline.txt; see docs/USER_GUIDE.md in Previously's source
for all of them: https://git.layered.work/phranck/previously-bm
