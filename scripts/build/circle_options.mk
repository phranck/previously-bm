#
# Circle's options: the defines circle-stdlib's configure writes into
# Circle's Config.mk with -o (scripts/build/libraries.mk), so that Circle,
# newlib, the addons and the kernel are all built with them. The host
# tests of the patches build Circle's code with them as well
# (patches/circle/module.mk).
#
# The emulator runs on core 1 (ARM_ALLOW_MULTI_CORE). Circle's framebuffer
# takes no DMA channel for copying areas, which the kernel never asks of it
# (NO_SCREEN_DMA_BURST_LENGTH). FatFs keeps the cluster map of a big file
# (FF_USE_FASTSEEK, patches/circle/fatfs_cluster_map.diff).
#

PRVSLY_CIRCLE_OPTIONS := ARM_ALLOW_MULTI_CORE NO_SCREEN_DMA_BURST_LENGTH FF_USE_FASTSEEK=1
