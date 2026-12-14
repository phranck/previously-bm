# Qualifying boot firmware updates

The signed payload is described in [Releasing](releasing.md). The admin still installs only the kernel. No device has qualified a firmware switch in this work.

## Why the kernel switch is insufficient

- `interface/admin-update/release_update.cpp` verifies the signed list and streams one kernel into `KernelBlocks`. `CardKernelStore::Commit` hands it to `PutKernelInPlace` in `interface/admin-kernel/kernel_place.cpp`. That switches the prefix and removes the previous kernel. The device tree check in `boards/raspberry-pi/admin/card_kernel_store.cpp` looks for matching names. It cannot certify a matching firmware generation.
- `card/config.txt` has one shared prefix line and a root command line. The [Raspberry Pi boot options](https://www.raspberrypi.com/documentation/computers/config_txt.html#start_file-fixup_file) require a matched Pi 4 firmware pair. The EEPROM bootloader ignores those options in included files. Pi 5 and 500 ignore the pair entirely. A change to the kernel prefix alone gives no evidence about the pair, ARM stub or overlays.
- `scripts/build/card_image.py` creates one FAT32 partition. `OnePartition` in `core/storage/card_partition.cpp` rejects a second partition for growth. An existing card may already fill its medium. Never shrink it, assume space after it, or modify its MBR during an update.
- `Kernel::StartCard` in `boards/raspberry-pi/kernel/pi_kernel.cpp` chooses a device using boot mode and may fall back to another device. `card::Mount` selects a volume by device. On eMMC, `OpenEmmc` in `boards/raspberry-pi/storage/card_growth.cpp` can map SD2 to the bounded FAT32 disk-image area using the disk wrappers in `scripts/build/kernel.mk`. The second MBR entry may also hold [native NeXT disks](emmc.md). Never use SD2, the second partition or unallocated space as an implicit staging target. The normal reboot in Circle's `lib/sysinit.cpp` requests a reset without selecting a trial.

## Admin preflight and isolation

`ReleaseUpdate` checks the archive digest from the verified list and the canonical USTAR layout in one bounded pass. It compares all files including both copies of each device tree. For comparison it normalizes the kernel prefix and the locally selected arm boost. It ignores blank lines, line endings and full-line comments such as the earlier F12 menu name. The prefix marker, sections and order of all directives must still match. A changed or unreadable set never starts a kernel-only install. The Pi supplies only a reader for this check. It has no staging target, partition number or promotion operation.

For host qualification, an explicit `BootStage` supplies an exclusive directory. A second transfer must match the first inventory and signed digest. The job hashes each closed file on readback, mirrors each tree into `kernel/`, copies the local command line, applies the local boost to stock settings and streams the signed kernel for this board into the root. Other configuration differences retain the exact original in `local-config.txt` for reconciliation. No such generation is approved to boot. A write failure discards only this job's directory. Failed cleanup is reported separately. Even complete staging ends with the switch unavailable, with no change flag or restart.

## Offline partition fixture

Run `make -f scripts/build/host_tests.mk python/scripts/build/boot_trial_test.py` with mtools installed. Each test uses new regular files in a private temporary directory and removes only its own directory. To retain a verified simulation for inspection, run `python3 scripts/build/boot_trial.py --active A` or `--active B`. Each invocation prints a new directory containing `simulation.img`, the detached `candidate.fat` and `layout.json` with sector offsets and SHA-256 digests. The tool accepts no device or existing image. Never flash this simulation. It uses synthetic binary payloads and cannot boot.

The layout adapts the [Raspberry Pi partition trial example](https://www.raspberrypi.com/documentation/computers/config_txt.html#autoboot-txt) to a bare-metal experiment with one shared data partition. All four primary MBR entries are used. Each FAT32 volume spans 81,920 sectors of 512 bytes.

| Entry | First sector | Role |
| --- | ---: | --- |
| 1 | 8192 | Fixed `autoboot.txt` with `tryboot_a_b=1` and default and trial selections |
| 2 | 90112 | A with its own config, command line, firmware and kernels |
| 3 | 172032 | B with the same inventory and distinct contents |
| 4 | 253952 | Shared disposable settings and disk data |

The fixture checks the exact MBR, FAT geometry, paths and bytes. It transfers a complete candidate volume into the inactive extent. Interruptions at byte offsets cover metadata, both FATs and file data. The test hashes the entire protected area, including the selector, active volume and data partition, before retrying. These are host file writes. They do not model controller persistence or prove safe promotion.

**Kernel constraint.** `card::Mount` in `boards/raspberry-pi/storage/card.cpp` mounts by device. With `FF_MULTI_PARTITION=0`, Circle FatFs scans for the first FAT volume. On this fixture it opens the selector at sector 8192. The current kernel therefore cannot use this layout for a device trial. Explicit boot and data volume binding, independent of the existing eMMC disk mapping, must precede any such test.

### Host mount qualification

The same make target passes the verified image on read-only standard input to `fatfs_card_partition_test --trial`. The test matches the file system device and inode against the creator's open handle before copying into `MemoryCard`. It reproduces the first-volume mount, then uses `tests/circle/boot_trial_mapping.hpp` with the pinned Circle FatFs. It supplies simulated bootloader partition and trial observations for both normal and trial starts in both directions. The selector is read through an explicit read-only extent. The reported partition must match its corresponding selection.

Only inside this host process, `SD:` exposes the selected boot slot read-only and `USB:` exposes the data partition. These names are FatFs drive indices. No USB device is accessed. `SD2:` stays unavailable. The test reuses the bounded sector transfers from `core/storage/emmc_runtime.hpp`. Only the memory copy of the data partition becomes writable after checking geometry, identity, both volume roles and generation markers. A remount checks a written file and compares all preceding sectors with the snapshot.

The file identity and simulated observations qualify the host experiment only. A future device trial must independently identify the physical medium, obtain the actual bootloader properties and bind an exclusive device for the mount lifetime. The production mount and eMMC mappings remain unchanged.

## Measurement candidate

Use the [documented partition trial](https://www.raspberrypi.com/documentation/computers/config_txt.html#autoboot-txt) on disposable media first. Keep a separate initial FAT partition with the selector, two independent FAT boot partitions A and B, and shared disposable application data. Map data and boot volumes explicitly. Verify the device identity, geometry, non-overlap, actual boot partition and trial state before any write. Never target a fallback mount. This is a new test layout. A migration for existing single-partition cards is unresolved.

Stage a full generation only on the inactive partition. Verify the signature before trusting any digest, bind kernel and archive to that same list, require the exact regular-file inventory and reject duplicate or redirected paths. Preserve local settings including arm boost and command line. Rebuild any required prefix tree copies from that generation. Close, flush, remount and hash every staged file. Reject an unknown layout or ambiguous local edits. Leave the old generation intact throughout.

Trial B once with A still the default. Confirm the actual partition and trial flag from the device tree, the expected firmware, kernel banner, mounted data, admin and Workspace. Require a second normal cold start back on A before testing promotion. Repeat in reverse. A successful trial does not qualify a permanent switch. An interrupted rewrite of the sole selector can still break both slots. Reject any design that cannot recover from a torn selector independently of the running kernel. In particular, a FAT rename or a single-sector edit alone is insufficient evidence.

## Physical acceptance

1. Coordinate through Control. Reserve the named board through `tests/pi/pilock.py` for every operation. Use only a verified disposable medium, disconnect every user and rescue medium and keep an independent restore image. Confirm the fixture can recover a board that never reaches networking. Record board revision, EEPROM version, boot order, power controller, medium ID and image hashes.
2. Use independently powered serial capture and independently switched board power without backfeeding. Record the power rail and write activity on a common time base. Capture the kernel UART on GPIO14/15 at 115200 baud. With `PRVSLY_TEST_API=1`, look for `Bootloader partition=` and `Bootloader tryboot=` before the mount. An unavailable property cannot confirm the selected slot. Record the bootloader trace or other independent evidence of which firmware files were loaded as well.
3. On next4 and next5 interrupt power during data, FAT and directory writes, flush, trial preparation, the trial itself, promotion and cleanup. Cover both directions. Count a mid-write cut only with a trace showing overlap. Include a bad candidate and a failed health check. After each cut restore power without a repair or alternate boot medium. Record the boot ID, selected slot, hashes of both sets, settings, admin status and Workspace. Require the previous set on failure and only a complete verified set after promotion.
4. Repeat the functional update, rollback and cold start checks on next4, next5 and next500. Stop on any mixed set, missing evidence, unexpected device or offline board. Keep external logs with the run record.

## Isolated checks

Run `make -f scripts/build/host_tests.mk python/scripts/build/release_test.py run/build/host/interface/admin-update/release_update_test run/build/host/tests/circle/fatfs_card_partition_test`. The release update test runs the real job with a memory transport, a controlled signature verdict and a disposable filesystem directory. It checks malformed inputs, a changed second transfer, space exhaustion, short writes, readback damage, failed cleanup and a fresh attempt. The release tests use disposable signing keys.

The last test runs Circle FatFs against sparse memory only. It stops accepting writes at each disk call boundary, discards the mount and checks every original file on a fresh mount. Direct replacement loses the old set at some boundaries. Separate staging preserves it in this model. The model excludes torn sectors, flash translation, write reordering, physical power loss and bootloader selection.
