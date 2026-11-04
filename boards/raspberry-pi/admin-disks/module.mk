# boards/raspberry-pi/admin-disks: The Pi's side of the admin's disk routes: the SD card through FatFs, and the NeXT's SCSI drives through the emulator's settings.

MODULES += boards/raspberry-pi/admin-disks
boards/raspberry-pi/admin-disks.interface := boards/raspberry-pi/admin-disks/card_disk_store.hpp
boards/raspberry-pi/admin-disks.sources := boards/raspberry-pi/admin-disks/card_disk_store.cpp
boards/raspberry-pi/admin-disks.depends := boards/raspberry-pi/storage core/memory core/next core/text emulator/previous/machine interface/admin-disks
boards/raspberry-pi/admin-disks.tests :=
