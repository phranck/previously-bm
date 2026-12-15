# Releasing

A release of Previously is a release on [phranck/previously-bm](https://github.com/phranck/previously-bm/releases), tagged `v` and the number `RELEASE` in `scripts/build/version.py`, such as `v0.2.0`. A Pi updates itself from these releases, and Raspberry Pi Imager writes a new card from them. Each release carries exactly what those two need and nothing else:

| File | What it is |
|---|---|
| `previously-pi4.img` | The kernel for the Pi 4 B and Pi 400, a release build |
| `previously-pi5.img` | The kernel for the Pi 5, Pi 500 and Pi 500+, a release build |
| `previously-boot.tar` | Boot files for both boards with their licences |
| `SHA256SUMS` | One line per kernel and one for the boot archive, its SHA-256 as hex, two spaces and its name, as `sha256sum` writes it |
| `SHA256SUMS.sig` | The signature of `SHA256SUMS`'s bytes: ECDSA on the curve P-256 over their SHA-256, DER-encoded |
| `previously-bm.rpi-imager-manifest` | The list Raspberry Pi Imager opens, with an entry for the Pi 5 and one for the Pi 4 for each system, NeXTSTEP 3.3 first. Each names its system's card image of this release on the mirror, its sizes and the SHA-256 the Imager checks it against, and its description reads "Previously <release> on bare metal, with <system> on a NeXTcube Turbo." (`scripts/build/imager_manifest.py`) |

A Pi installs a kernel only where `SHA256SUMS.sig` verifies with the public key compiled into its kernel and the kernel it downloaded has the digest `SHA256SUMS` lists for it.

## Boot files

`scripts/build/boot_archive.py` writes an uncompressed USTAR archive with sorted regular files, fixed permissions and zero timestamps. A release takes the bytes from the checked card. A test prerelease uses the same inputs directly from the build and the pinned firmware cache. The one archive keeps paths such as `overlays/bcm2712d0.dtbo` out of `SHA256SUMS`. Existing kernels reject a slash anywhere in a listed name.

The archive contains the board-specific entries of `scripts/build/firmware.json` (the Pi 4's matched `start4.elf` and `fixup4.dat`, both families' device trees, overlays and notices), Circle's Pi 4 ARM stub, `LICENSE.txt` and the stock `config.txt`. See [acknowledgments](acknowledgments.md) for sources and licences. The Pi 5's EEPROM, Wi-Fi firmware, local settings, `cmdline.txt`, ROMs and disks are outside this update.

The admin accepts a legacy release when both the archive and its digest are absent. Otherwise it requires exactly one archive of at most 8 MiB and a digest in the same signed list as the kernel. It checks the complete stream before writing. Changes to the inventory or tar format need a matching change to the reader in `interface/admin-update/boot_update.cpp` and a migration plan for earlier readers.

Matching installed files keep the kernel-only switch. Changed files require a supported SD installation and a successful [one-shot firmware trial](boot-update-validation.md). Publish a compatible kernel with trial support before releasing changed boot files. Earlier clients can only install the kernel. Keep boot files compatible until the device checks pass. Never unpack the archive over a running card. Existing drafts made without the archive fail this script's exact asset check. Verify such drafts with the release tooling at their own commit.

## The card images on the mirror

The card images hold NeXT software and ROMs, so they are never release assets on GitHub. They lie on the own mirror, `https://previous.li/nextfiles/cards/bm/v<RELEASE>/`, one for each NeXT system, as `previously-bm-nextstep-3.3.img.xz`. The manifest above points the Imager there. Each image is one FAT32 partition of 3.5 GiB behind an MBR, compressed with xz (`scripts/build/card_image.py`). It holds the card `make card` stages and the system:

- the system's disk as `disks/<system>.dd` and the three ROMs that come with it in `roms`, unpacked from the mirror's archive `https://previous.li/nextfiles/systems/<system>.7z`;
- `previous.cfg`, a NeXTcube Turbo that starts from that disk in SCSI Disk 0.

`build/desktop/card-system` (`boards/desktop/card-system/`, built by `make desktop`) unpacks the archive and writes `previous.cfg` with the Pi's own code: it checks the archive's size and SHA-1 against `kKnownSystems` and each file against the CRC the archive names. So a card starts its system with no network at all. The image's FAT has entries for a partition as long as an MBR holds, so the kernel can grow the partition on first start from SD (`core/storage/card_partition.hpp`). USB and eMMC keep the original start partition. The [eMMC layout](emmc.md) leaves boot files on that partition.

The mirror is a webspace that previous.li's own publication fills too. The script reaches it over SFTP with `lftp`, through `ssh` with the host keys in previous.li's `.github/known_hosts`, and puts each release's images into `website/nextfiles/cards/bm/v<RELEASE>/` (`scripts/build/card_mirror.py`). It then removes every other release's folder there but the latest published release's, so the images of the release a person can install stay. It never touches `nextfiles/systems` or Previously for Raspberry Pi OS's `nextfiles/cards/linux`. The SFTP account is read from `~/.secrets` on the Mac, from the lines that set `W4Y_PRVSLY_FTP_URL` (as `sftp://host`), `W4Y_PRVSLY_FTP_USER` and `W4Y_PRVSLY_FTP_PASSWORD` (`scripts/build/secrets_file.py`). Only these three lines are read, and nothing of the file is run. The password reaches `lftp` through the environment, never a command line or a file, and no message shows it.
## The release key

The private key lives only in the login Keychain of the Mac that cuts releases, as a generic password: service `previously-bm-release-signing-key`, account `previously-bm`, label `previously-bm release signing key (ECDSA P-256)`. Its value is the base64 of the key's PKCS #8 DER form. It never goes into the repository, onto a Pi, into a file or into a log. The script reads it from the Keychain with `security` and hands it to `openssl` through a pipe.

The public key is `kReleaseKey` in `interface/admin-kernel/release_key.hpp`, as DER SubjectPublicKeyInfo, which `mbedtls_pk_parse_public_key()` reads. The script checks every signature against those bytes too, so the script and the kernel cannot check with different keys.

The pair was made once with

```bash
python3 scripts/build/release.py --create-key
```

which makes the key in memory, puts the private half into the Keychain through `security`'s standard input, reads it back, and prints the public half as the lines of `kReleaseKey`. It refuses where the Keychain already holds the key. A new pair would leave every Pi that has the old public key unable to install a release signed with the new one, so the pair is not replaced.

## Cutting a release

The release is cut on the Mac that holds the key, from a clean checkout of `main` at the commit to release, with `RELEASE` in `scripts/build/version.py` set to the new number. Where the code of the Cockpit, the menu F12 opens, changed since the release before, `COCKPIT_RELEASE` there is raised too. The Web Admin's number is the one `previously-admin/interface/version.js` holds at the tag this tree pins. `gh` has to be signed in to an account that may write releases of `phranck/previously-bm`, `openssl`, mtools (`brew install mtools`) and `lftp` (`brew install lftp`) have to be on the `PATH`, and `~/.secrets` has to hold the mirror's account.

```bash
PRVSLY_DISK=/path/to/nextstep-3.3.dd PRVSLY_ROMS=/path/to/your/roms python3 scripts/build/release.py --notes-file NOTES.md
```

The script makes the card with `make card`, which runs every test and ends with `scripts/build/check_card.py --release`, and then checks the card that way once more itself. So a release never carries a test build, a kernel built from uncommitted files, or the NeXT agent of the test Pis. `PRVSLY_DISK` and `PRVSLY_ROMS` have to be set, so none of the desktop simulator's tests is left out. The script then writes `SHA256SUMS` over the two kernels and the boot archive, signs it with the key from the Keychain, makes the card image of `build/card` for each system, and writes the Imager manifest for them with the boards as Raspberry Pi's own list describes them. It takes the systems' archives from `build/system-archives`, and fetches into it any that are missing, so a second run fetches nothing. The six images are made side by side. It checks the files itself, puts the images on the mirror, creates the draft release `v<RELEASE>` at the checked-out commit, titled `Previously <RELEASE>`, with `NOTES.md` as its body and the other files attached. Under the notes it adds a table of the release's parts: Previously BM, the Cockpit and the Web Admin, each with its number and, against the release tag before, whether it changed. The script refuses a commit that pins a Web Admin without a number. It also refuses a pin that is not the commit of the Web Admin's tag for its number, such as `v1.1.1` for 1.1.1, because a pin past that tag carries changes the number does not name, and the table would call them unchanged. Last, it downloads the files again into a new folder, and the images from the mirror, compares the kernels and boot archive with `SHA256SUMS`, verifies the signature with `kReleaseKey`, and checks that the manifest names each image with its sizes and its SHA-256. It prints the draft's address once all of that passed. A draft already there under the tag is refused, so a second run needs the old draft deleted first.

The draft stays a draft. Its notes can be edited on GitHub. Once they are final,

```bash
python3 scripts/build/release.py --publish
```

downloads the draft's files and the images on the mirror once more, checks them the same way, and publishes the release only where every check passes and the draft's commit is on `main` of `origin`. Publishing creates the tag. Nothing else publishes a release.

## A prerelease for the test Pis

A test build of the kernel also takes prereleases when it looks for a new release, so the update through the admin can be tried on the test Pis without a release. On the Mac that holds the key,

```bash
python3 scripts/build/release.py --prerelease 0.2.1-test --notes-file NOTES.md
```

builds both kernels as test builds that report `0.2.1-test`, writes and signs `SHA256SUMS` over them and the boot archive, and publishes them at once as the prerelease `v0.2.1-test` at the checked-out commit. A prerelease carries only the two kernels, `previously-boot.tar`, `SHA256SUMS` and `SHA256SUMS.sig`. Its version needs a suffix after the number, so it never takes the tag of a release. The script checks the five files it downloads again as it checks a draft.

```bash
python3 scripts/build/release.py --delete-prerelease 0.2.1-test
```

deletes the prerelease and its tag, and refuses a release that is not a prerelease. A release build never sees a prerelease, so one left behind changes nothing for a Pi that runs a release, but every test Pi would find it.

`scripts/build/release_test.py` tests on the host what needs neither the Keychain, `~/.secrets`, GitHub nor the mirror: the tag, the table of the parts, a Web Admin pinned on its number's tag, past it and without it in a repository of the test's own, the lines of `SHA256SUMS` and the files they leave out or add, the signature with a key of the test's own, a changed `SHA256SUMS` that no longer verifies, a manifest that does not name the images, an image missing, and `kReleaseKey` read from the header. `scripts/build/card_image_test.py` tests the image's MBR, its FAT32 partition, the FAT that reaches past it and the files in it, the card's and a system's, with a stand-in for `card-system`. `boards/desktop/card-system/card_files_test.cpp` tests `card-system`'s unpacking and `previous.cfg` with a small archive, `scripts/build/card_mirror_test.py` the mirror's addresses, the account read from a secrets file, the upload and what a prune removes and `scripts/build/imager_manifest_test.py` the manifest's entries. `scripts/build/host_tests.mk` runs them all.
