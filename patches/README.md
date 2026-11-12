# Patches

## Circle

Circle comes from `phranck/circle` at `427d7d502876152604fc658caf8f5ca37503f15c`, through `phranck/circle-stdlib` at `a5ecfd9`. This integration contains all ten fixes prepared for upstream review. Each board's build (`scripts/build/libraries.mk`) copies the committed sources and builds them with Circle's options from `scripts/build/circle_options.mk`. The host tests live in `tests/circle/`.

Review pull requests #1 through #10 in `phranck/circle` target `develop`. They remain unmerged, and no pull request has been opened against `rsta2/circle`.

## circle-newlib

Each board's build (`scripts/build/libraries.mk`) applies the patches in `patches/circle-newlib/` to its copy of circle-newlib, in the order of their names, in the same step that builds Circle. The sources in `third_party/` stay as they are.

| Patch | Description |
| --- | --- |
| `lseek_64bit.diff` | Seeks keep newlib's full `_off_t` offset and return value through `_lseek` and the glue's `LSeek`. FatFs can then read and write a disk image above 2 GiB, and `SEEK_END` reports its size. A negative position or one that `FSIZE_t` cannot hold fails with `EINVAL` and a 64-bit `-1`. `lseek_64bit_test.cpp` runs the real glue and FatFs on the host with a generated FAT32 volume. |

## Previous

Each build (`scripts/build/previous_library.mk`) applies the patches in `patches/previous/` to a copy of the files they change, `previous-patched` in the build's folder, in the order of their names, and builds those files from the copy. The export in `third_party/previous` stays as `scripts/build/fetch_previous.py` made it. A patch changes C files directly in `third_party/previous/src`, in its CPU core's `cpu` folder, or in its `slirp` folder, which is built with SLiRP's flags, or the NeXTdimension's C++ files directly in its `dimension` folder, and its paths are relative to `third_party/previous` (`a/src/dma.c`). A patch never changes a header, because the files beside the original would go on reading the original. The build stops on a patch that names any other file, and `scripts/build/previous_patches_test.py` tests that rule. `docs/UPDATING.md` says how Previous is updated.

| Patch | Description |
| --- | --- |
| `file_written_hook.diff` | `File_Write()` (`src/file.c`), which writes the emulated disks, tells the host after each write that succeeded (`host_file_written()`, declared in `emulator/previous/host/prefix.h`). The host pushes the files out to the card once writing has stopped (`core/next/file_sync.hpp`), and counts the writes for the log. |
| `nd_message_hook.diff` | `NextDimension::send_msg()` (`src/dimension/dimension.cpp`) tells the board's i860 adapter of each message once it is in the board's port (`i860_cpu_device::message_sent()` in `emulator/previous/dimension/i860.hpp`). The port is private to the board, and an i860 that only waits rests until a message waits for it (`emulator/dimension/i860_rest.hpp`), which whoever lets it rest has to see without taking the message. |
| `nd_shared_registers.diff` | Where the NeXTdimension's i860 runs on the spare core, the m68k and the i860 change three of the board's registers at the same time: the memory controller's `csr0`, and the NBIC's `intstatus` and `remInter` (`src/dimension/nd_devs.cpp` and `src/dimension/nd_nbic.cpp`). Each change of their bits is one atomic step, each read one atomic load, and each whole write of `csr0` one atomic store (`emulator/previous/dimension/shared_register.hpp`). Without the patch, a blank the i860 marks in `csr0` can undo a write of the m68k, and either core can lose the other's change of the interrupt toward the m68k. A write of `csr0` with the reset bit stores the value without that bit in one store, which is the value Previous's own write and clear of the bit leave there. On one core every register ends with the value Previous's own code gives it. `emulator/previous/dimension/shared_register_threads_test.cpp` runs the atomic calls on two threads under ThreadSanitizer, one storing a register whole while the other sets and clears bits, and two setting and clearing bits each. |
| `ntp_clock_set.diff` | The time server (`ntp_input()` in `src/slirp/ntp.c`) answers a time request only once the host's clock is set (`host_clock_is_set()`, declared in `emulator/previous/host/prefix.h`). The Pi's clock counts from 1970 until its NTP sets it, and the guest would take that for the date. |
| `ram_allocated_hook.diff` | `memory_init()` (`src/cpu/memory.c`) tells the host how many bytes of RAM it allocated (`host_ram_allocated()`, declared in `emulator/previous/host/prefix.h`), and `memory_uninit()` tells it `0` once they are freed. The size depends on the machine: 128 MB for a Turbo, 32 MB for any other color machine and 64 MB for the rest, whatever their banks are set to. The admin shows it as the emulator's memory (`prvsly_next_ram_megabytes()`). |
| `scsi_residual_log.diff` | The SCSI and magneto-optical DMA channel (`src/dma.c`) log "Starting with N residual bytes in DMA buffer" at `LOG_DMA_LEVEL`, which is `LOG_DEBUG`, and not as a warning. A system start can write dozens of these lines, and the log goes to the card. `tests/desktop/run.py` checks that the start writes none. |
| `scsi_card_errors.diff` | `scsi.c`'s read and write of a disk image (`scsi_read_sector()` and `scsi_write_sector()`) report a failed `File_Read()` or `File_Write()` as CHECK CONDITION with a medium error: the unrecovered read error (`11h/00h`) or the write error (`0Ch/00h`), with the failed block in the sense information. The block is not counted as done. Before, the guest received GOOD for a block that was not read or written. `emulator/previous/host/scsi_read_error_test.cpp` checks it. |
