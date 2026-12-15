"""Offline four-partition experiment. No device input, boot request or promotion.

Run with Python and mtools. Only a fresh private directory receives output.
The kernel and firmware payloads are deliberately synthetic.
"""

import argparse
import hashlib
import json
import os
import shutil
from pathlib import Path
import struct
import tempfile

import boot_fixture
import card_image as image
import check_card

SECTOR = image.SECTOR_BYTES
FIRST = image.PARTITION_START_SECTOR
# 40 MiB per simulated volume, enough clusters of one sector for FAT32.
SECTORS = 40 * 1024 * 1024 // SECTOR
SIZE = SECTORS * SECTOR
ROLES = ("selector", "A", "B", "data")
START = {role: FIRST + index * SECTORS for index, role in enumerate(ROLES)}
LENGTH = (FIRST + len(ROLES) * SECTORS) * SECTOR
EPOCH = 1704067200
CHUNK = 256 * SECTOR


class InvalidTrial(Exception):
    """The layout or a generation failed validation."""


def selector(active):
    """Raspberry Pi autoboot.txt partition trial. Never change this during staging."""
    default, trial = {"A": (2, 3), "B": (3, 2)}[active]
    return f"[all]\ntryboot_a_b=1\nboot_partition={default}\n[tryboot]\nboot_partition={trial}\n".encode()


def generation(label):
    """Use the host release inventory, distinct binary patterns and both prefix trees."""
    files = dict(boot_fixture.fixture())
    for name in list(files):
        if name.endswith((".elf", ".dat", ".bin", ".dtb", ".dtbo")):
            files[name] += label.encode()
        if name.endswith(".dtb"):
            files["kernel/" + name] = files[name]
    for name in check_card.KERNELS:
        files[name] = (name + label).encode() * 16384
    files["cmdline.txt"] = b"hostname=isolated-trial\n"
    return files


def header():
    """Exactly four primary entries. No room for a separate eMMC allocation."""
    sector = bytearray(SECTOR)
    struct.pack_into("<I", sector, image.DISK_ID_OFFSET, 0x41425453)
    for index, start in enumerate(START.values()):
        image.PARTITION_ENTRY.pack_into(sector, image.PARTITION_ENTRY_OFFSET + index * image.PARTITION_ENTRY.size,
                                        image.INACTIVE, image.CHS_PAST_REACH, image.FAT32_LBA,
                                        image.CHS_PAST_REACH, start, SECTORS)
    sector[image.BOOT_SIGNATURE_OFFSET:] = image.BOOT_SIGNATURE
    return sector


def digest(stream, offset, length):
    """Hash an exact byte extent without loading the medium into memory."""
    stream.seek(offset)
    result = hashlib.sha256()
    while length:
        block = stream.read(min(CHUNK, length))
        if not block:
            raise InvalidTrial("Short read")
        result.update(block)
        length -= len(block)
    return result.hexdigest()


def readback(folder, target, files):
    """Open FAT afresh with mtools and compare every path and payload."""
    with tempfile.TemporaryDirectory(dir=folder) as scratch:
        image.mtools(["mcopy", "-i", target, "-s", "-Q", "::/*", scratch])
        root = Path(scratch)
        actual = {p.relative_to(root).as_posix(): p.read_bytes() for p in root.rglob("*") if p.is_file()}
        if actual != files:
            raise InvalidTrial("FAT inventory or payload mismatch")


def format_volume(folder, role, files, stream):
    """Format a private file, never the whole disk or a caller-supplied device."""
    stream.truncate(SIZE)
    target = stream.name
    image.mtools(["mformat", "-i", target, "-F", "-T", str(SECTORS), "-H", str(START[role]), "-c", "1",
                  "-h", str(image.HEADS), "-s", str(image.SECTORS_PER_TRACK), "-v", "TEST" + role.upper(),
                  "-N", "%08x" % START[role], "::"], EPOCH)
    with tempfile.TemporaryDirectory(dir=folder) as scratch:
        root = Path(scratch)
        for name, content in sorted(files.items()):
            if Path(name).is_absolute() or ".." in Path(name).parts:
                raise InvalidTrial("Unsafe fixture path")
            path = root / name
            path.parent.mkdir(exist_ok=True)
            with path.open("xb") as target_file:
                target_file.write(content)
            os.utime(path, (EPOCH, EPOCH))
        image.mtools(["mcopy", "-s", "-Q", "-i", target, *sorted(map(str, root.iterdir())), "::/"], EPOCH)
    readback(folder, target, files)
    return digest(stream, 0, SIZE)


class Trial:
    """One private image and a detached candidate. Writes use their original exclusive handles."""

    def __init__(self, active):
        self.inactive = {"A": "B", "B": "A"}[active]
        self.active = active
        self.folder = Path(tempfile.mkdtemp(prefix="previously-boot-trial-"))
        try:
            self.disk = (self.folder / "simulation.img").open("x+b", buffering=0)
            self.candidate = (self.folder / "candidate.fat").open("x+b", buffering=0)
            self._build(active)
        except BaseException:
            self.close()
            shutil.rmtree(self.folder)
            raise

    def _build(self, active):
        self.disk.write(header())
        self.disk.truncate(LENGTH)
        self.leading = digest(self.disk, 0, FIRST * SECTOR)
        self.files = {"selector": {"autoboot.txt": selector(active)}, active: generation("active"),
                      self.inactive: generation("previous"), "data": {"previous.cfg": b"[Boot]\nnBootDevice = 1\n",
                                                                      "disks/test.dd": bytes(range(256)) * 64}}
        self.hashes = {}
        for role, files in self.files.items():
            with tempfile.NamedTemporaryFile(dir=self.folder, buffering=0) as volume:
                self.hashes[role] = format_volume(self.folder, role, files, volume)
                volume.seek(0)
                self.disk.seek(START[role] * SECTOR)
                while block := volume.read(CHUNK):
                    if any(block):
                        self.disk.write(block)
                    else:
                        self.disk.seek(len(block), os.SEEK_CUR)
        self.new = generation("candidate")
        self.expected = format_volume(self.folder, self.inactive, self.new, self.candidate)
        self.verify(staged=False)

    def close(self):
        """Release file handles. Only the test that created this directory may remove it."""
        for name in ("disk", "candidate"):
            stream = getattr(self, name, None)
            if stream is not None:
                stream.close()

    def protected(self):
        """Reject foreign, overlapping, truncated or changed media before writing."""
        self.disk.seek(0)
        if (os.fstat(self.disk.fileno()).st_size != LENGTH or self.disk.read(SECTOR) != header()
                or digest(self.disk, 0, FIRST * SECTOR) != self.leading):
            raise InvalidTrial("Unexpected MBR or image length")
        if ((self.active, self.inactive) not in (("A", "B"), ("B", "A"))
                or self.files["selector"]["autoboot.txt"] != selector(self.active)):
            raise InvalidTrial("Invalid slot pair")
        for role in ROLES:
            if role != self.inactive and digest(self.disk, START[role] * SECTOR, SIZE) != self.hashes[role]:
                raise InvalidTrial("Changed " + role)

    def verify(self, staged):
        """Verify the complete slot and reopen each bounded FAT from the combined image."""
        self.protected()
        expected = self.expected if staged else self.hashes[self.inactive]
        if digest(self.disk, START[self.inactive] * SECTOR, SIZE) != expected:
            raise InvalidTrial("Incomplete inactive generation")
        for role, start in START.items():
            offset = start * SECTOR
            self.disk.seek(offset)
            boot = self.disk.read(SECTOR)
            if (boot[510:] != image.BOOT_SIGNATURE or struct.unpack_from("<H", boot, 11)[0] != SECTOR
                    or struct.unpack_from("<II", boot, 28) != (start, SECTORS) or boot[82:90] != b"FAT32   "):
                raise InvalidTrial("Invalid FAT geometry for " + role)
            files = self.new if staged and role == self.inactive else self.files[role]
            readback(self.folder, image.MTOOLS_IMAGE % (self.disk.name, offset), files)

    def stage(self, stop=None):
        """Copy the inactive volume only, optionally interrupting after exactly STOP bytes."""
        if stop is not None and not 0 <= stop < SIZE:
            raise ValueError("Interruption outside the inactive partition")
        self.protected()
        if os.fstat(self.candidate.fileno()).st_size != SIZE or digest(self.candidate, 0, SIZE) != self.expected:
            raise InvalidTrial("Changed candidate")
        self.candidate.seek(0)
        self.disk.seek(START[self.inactive] * SECTOR)
        written = 0
        while written < SIZE:
            if written == stop:
                raise InterruptedError(written)
            count = min(CHUNK, SIZE - written, stop - written if stop is not None else CHUNK)
            block = self.candidate.read(count)
            if len(block) != count or self.disk.write(block) != count:
                raise InvalidTrial("Short transfer")
            written += count
        os.fsync(self.disk.fileno())
        self.verify(staged=True)


def main():
    """Leave a verified non-bootable simulation and its expected partition hashes for inspection."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--active", choices=("A", "B"), default="A")
    trial = Trial(parser.parse_args().active)
    try:
        trial.stage()
        manifest = {"simulation_only": True, "default": trial.active, "trial": trial.inactive,
                    "image_sha256": digest(trial.disk, 0, LENGTH),
                    "sector_bytes": SECTOR, "sectors_per_partition": SECTORS, "first_sectors": START,
                    "sha256": {**trial.hashes, trial.inactive: trial.expected}}
        with (trial.folder / "layout.json").open("x") as output:
            json.dump(manifest, output, indent=2)
        print(trial.folder)
    finally:
        trial.close()


if __name__ == "__main__":
    main()
