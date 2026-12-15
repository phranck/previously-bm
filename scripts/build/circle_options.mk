#
# Circle's options: the defines circle-stdlib's configure writes into
# Circle's Config.mk with -o (scripts/build/libraries.mk), so that Circle,
# newlib, the addons and the kernel are all built with them. The host
# tests build Circle's code with them as well (tests/circle/module.mk).
#
# The emulator runs on core 1 (ARM_ALLOW_MULTI_CORE). Circle's framebuffer
# takes no DMA channel for copying areas, which the kernel never asks of it
# (NO_SCREEN_DMA_BURST_LENGTH). FatFs keeps the cluster map of a big file
# (FF_USE_FASTSEEK), and its disk layer reads ahead of small sequential reads
# (FATFS_READ_AHEAD, addon/fatfs/diskio.cpp), which the host test of the
# read-ahead sets for itself (tests/circle/module.mk).
#
# FatFs refuses to remove or rename a file or folder that is open (FF_FS_LOCK),
# so neither core pulls one away from under the other. It keeps 64 open at
# once, where the kernel keeps 39 at most (#262), and a 65th fails to open.
# Opens of one file share it, for reading and writing alike
# (FF_FS_LOCK_SHARED_OPENS, addon/fatfs/ff.c), so the log stays readable
# while it is written.
#

# On a CM4 only, probe PCIe before selecting the USB host. The internal
# controller needs the matching [cm4] section in card/config.txt.
PRVSLY_CIRCLE_OPTIONS := USE_XHCI_CM4_AUTO ARM_ALLOW_MULTI_CORE NO_SCREEN_DMA_BURST_LENGTH FF_USE_FASTSEEK=1 FATFS_READ_AHEAD \
                         FF_FS_LOCK=64 FF_FS_LOCK_SHARED_OPENS=1
