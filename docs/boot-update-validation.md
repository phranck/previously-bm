# Qualifying boot firmware updates

The [release archive](releasing.md) and this board's kernel share a signed list. The one-shot SD path is implemented. Its hardware acceptance is open. No physical power-loss guarantee is made.

## Existing cards

`ReleaseUpdate::ChooseRelease` accepts kernel-only releases when neither archive nor digest exists. Otherwise `CheckBootUpdate` reads the whole bounded USTAR stream before writing, verifies the signed digest and checks each regular file against the fixed inventory. It compares both kernel slots, normalizing comments, CRLF, prefix and local ARM boost. Matching files keep the existing kernel path.

For changed files `CardBootTrial` requires SD boot mode, a mounted SD card, partition 1 and an explicit bootloader trial observation. USB drive enumeration cannot prove which drive booted. The eMMC data area, SD2 and the MBR are never staging destinations. A foreign `tryboot.txt`, `autoboot.txt`, `boot.img` or `tryboot.img` prevents staging. The admin does not change EEPROM. On Pi 4 it requires a bootloader build from December 2022 or later for [long firmware names](https://github.com/raspberrypi/rpi-eeprom/blob/master/firmware-2711/release-notes.md) and a readable VideoCore build ID.

1. `BootTrial::Begin` probes up to 64 names from `pv000001` to `pv000064`. A probe error stops the operation. Creation is exclusive. A second verified transfer fills the directory. Readback checks each file and the signed kernel. A failed stage removes only its newly created entries. Previously retains completed directories, including failed boots, and stops when the names or free space run out.
2. The initial selector names the matched [start_file and fixup_file](https://www.raspberrypi.com/documentation/computers/config_txt.html#start_file-fixup_file) and ARM stub in that directory. Pi 5 and 500 ignore the firmware pair and use EEPROM. `os_prefix` selects `a/` or `b/` under the generation, each with device trees, overlay and `overlays/README`. Later kernel uploads alternate between these two slots. A permanent [boot ramdisk](https://www.raspberrypi.com/documentation/computers/config_txt.html#boot_ramdisk) would hide changes made to root settings and kernel slots.
3. The normal selector retains the local root command line, ARM boost and recognized numeric display edits. A trial command line adds a SHA-256 token binding the candidate files, version, original selector, command line and final selector. Ambiguous local settings stop the switch. `previous.txt` preserves the old selector byte for byte. `tryboot.txt` alone selects the private command. `BootTrial::Arm` rechecks the token before setting and reading back the [mailbox flag](https://github.com/raspberrypi/linux/blob/rpi-6.12.y/drivers/firmware/raspberrypi.c). The ordinary shutdown path notifies the firmware at reset.
4. [Tryboot](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html#fail-safe-os-updates-tryboot) is one-shot. If the candidate never reaches the admin, the next ordinary start still uses the original selector. There is no automatic reset of a hung board. The fallback admin retires a matching trial receipt into the candidate directory and reports the rollback. Unrecognized files stay in place.
5. After mounting, starting networking and binding the admin listener, `BootTrial::Confirm` requires the trial flag, command token, expected version and fresh file hashes. Pi 4 also checks the active mailbox hash against the embedded VideoCore build ID. The selector is compacted and padded to the original length. Promotion writes it in place, without removing the old directory entry or truncating the file. On error the updater verifies restoration, reporting `setup.boot-repair` if storage still fails. In that case preserve the card and the matching `previous.txt` for recovery. A persistent storage failure can prevent recovery.

## Device acceptance

Use the approved test medium and hold the board's lease via `tests/pi/pilock.py`. Record the original card hashes, boot mode, bootloader date and board revision. On early Pi 4 B revisions verify EEPROM write protection allows tryboot. Use an independently recoverable board and capture bootloader output, including the selected firmware paths. A matching build ID alone cannot distinguish two identical copies.

On next4, next5 and next500 check a signed update from the classic layout, a rejected trial, another attempt, promotion and a second ordinary restart. Check the kernel commit, boot partition, trial flag, actual loaded firmware and device trees, user settings, admin login, Workspace and both directions of the subsequent kernel switch. Exercise an older release without a boot archive. Stop on any mixed set or unresolved selector. No physical power interruption is part of this procedure.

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

## Isolated checks

Run `make -f scripts/build/host_tests.mk python/scripts/build/release_test.py run/build/host/interface/admin-update/release_update_test run/build/host/tests/circle/fatfs_card_partition_test`. The release update test runs the real job with a memory transport, a controlled signature verdict and a disposable filesystem directory. It checks malformed inputs, a changed second transfer, space exhaustion, short writes, readback damage, failed cleanup and a fresh attempt. The release tests use disposable signing keys.

The last test runs Circle FatFs against sparse memory only. It stops accepting writes at each disk call boundary, discards the mount and checks every original file on a fresh mount. Direct replacement loses the old set at some boundaries. Separate staging preserves it in this model. The model excludes torn sectors, flash translation, write reordering, physical power loss and bootloader selection.
