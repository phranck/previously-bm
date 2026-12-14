# eMMC-Memory

Press **F12** and choose **eMMC-Memory...** on a Compute Module running Previously from eMMC. The menu follows the mounted system device. An SD card on a Lite module or a USB boot keeps the entry hidden.

Back up the device before changing its partition table. Keep power connected. Previously leaves the existing start partition and its files in place. If that partition already covers the device, use **Disks...** for image files. Previously cannot shrink the partition.

## Choosing storage

| Choice | Space used | After restart |
| --- | --- | --- |
| Disk Images (FAT32) | All unallocated whole MiB, at least 512 MiB | In **Disks...**, use **Insert Disk...** and open **eMMC:**. **New Blank Disk...** saves images in its `disks` folder. Each file must be smaller than 4 GiB. |
| One NeXT Disk | One disk plus 1 MiB for metadata | Initialize the new SCSI disk in the guest. |
| Multiple NeXT Disks | Two to seven equal disks plus 1 MiB in total for metadata | Initialize each new SCSI disk separately in the guest. |

Choose 512, 1,024 or 2,047 MiB per native disk. The preview lists the free SCSI IDs it will use, the allocated space and the remainder. An empty CD drive still occupies its ID. Existing devices take precedence. Check the IDs again before initializing a disk in the guest.

**Apply...** opens a confirmation with **Cancel** focused. **Create** requests a clean guest shutdown. Previously checks the proposed area and shows progress. Escape or **Cancel** stops creation before publication. The guest may already be off. On success Previously restarts. This is a one-time allocation. Any remaining space stays unallocated. There is no operation to replace, extend or delete a layout.

## If creation stops

Restart Previously to inspect the layout again. If a valid interrupted operation is found, the panel offers the original layout for explicit confirmation. Occupied IDs prevent recovery. A foreign partition, inconsistent metadata, unexpected data or an I/O failure stops creation. Preserve the device for inspection if the layout cannot be verified. Do not initialize a partition that another operating system reports as unknown.

## Layout and limits

The release image starts its FAT32 partition at sector 8,192 and ends at 3,584 MiB including the leading gap. Firmware, kernels, ROMs and the original system stay there. The boot archive requires no second boot slot. A future boot layout needs a new allocation policy before it can reserve any of the same space.

The allocator validates the release MBR, FAT32 geometry and backup boot sector. It checks every sector of the requested extent for erased data (all zero or all FF), allowing exact initialization sectors on a confirmed retry. The second MBR entry is published last. A FAT32 volume uses type 0x0C. Type 0xDA contains native disks, each with a separate guest sector zero. Two descriptors in reserved sectors 2 and 3 record the geometry and target mask. A damaged or partially written MBR may require restoring a backup. Tests interrupt individual sector writes on disposable images. Physical power loss remains untested.

The common ceiling comes from [guest measurements](https://github.com/phranck/previously-bm/issues/566#issuecomment-7709683694) on isolated simulator disks. The test initialized a disk, rebooted and ran all five phases of `fsck -n`.

| Guest | 2,047 MiB | 2,048 MiB |
| --- | --- | --- |
| NeXTSTEP 2.2, 3.0 | Passed | Passed |
| NeXTSTEP 3.2 | Passed | Boot area too small |
| NeXTSTEP 3.3, OPENSTEP 4.0, 4.2 | Passed | Invalid superblock |

NeXTSTEP 3.3 and OPENSTEP 4.2 wrote multiple partitions on test disks of 4, 8 and 16 GiB. Their boot logs reported 4095 MB in all three cases. On the 16 GiB disk, a read of partition h reached sector zero. Earlier releases, NeXTSTEP 3.1 and OPENSTEP 4.1 have no confirmed result here. Release-kernel boot on the CM4 remains [a separate hardware check](https://github.com/phranck/previously-bm/issues/564).
