#!/usr/bin/env python3
"""Turns a staged card into the card images Raspberry Pi Imager writes, one for each known system.

    python3 scripts/build/card_image.py [--archives FOLDER] [CARD] IMAGES

CARD is build/card, which "make card" stages, unless given. IMAGES is the folder the compressed images go to, one
for each known system (known_systems.py), named as image_name() says, such as previously-bm-nextstep-3.3.img.xz.
Each image holds every file of CARD as CARD has it (docs/getting-started.md) and its system: the disk and the NeXT's
ROMs from the own mirror's archive of it, and previous.cfg for a NeXTcube Turbo that starts that disk, which
build/desktop/card-system (boards/desktop/card-system/, "make desktop") unpacks and writes with the Pi's own code.
So the Pi starts the system with no network at all. The archives are taken from FOLDER where it holds them as
<identifier>.7z, and fetched from the mirror into it otherwise (known_systems.mirror_archive()); without --archives
they are fetched into a folder of their own each time.

The image holds one partition, FAT32, which the Pi's firmware boots from. An MBR names the partition, as on the cards
the Imager writes for Raspberry Pi OS. The FAT has entries for a partition as long as an MBR holds, so the kernel
grows the partition and its file system to the card's end on its first start without moving a cluster
(core/storage/card_partition.hpp). The image is IMAGE_BYTES long, and xz compresses it, which the Imager unpacks as
it writes. mtools makes the file system and copies the files in, and Python's lzma compresses, so the Mac needs
nothing else (Homebrew's mtools). The systems' images are made side by side, as many at once as the Mac has cores.
"""

import argparse
import collections
import concurrent.futures
import lzma
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import urllib.request

import check_card
import known_systems

# The name a release gives the image of one system, by the system's identifier (release.py), which the Imager
# manifest points at (imager_manifest.py).
IMAGE_NAME = "previously-bm-%s.img.xz"
# The option of main() that names the folder of the archives.
ARCHIVES_OPTION = "--archives"
# The program that puts a system onto a card's folder (boards/desktop/card-system), as "make desktop" builds it.
PROGRAM = os.path.join(check_card.ROOT, "build", "desktop", "card-system")
# The name of a system's archive in the folder of the archives, by the system's identifier, as the mirror names it.
ARCHIVE_NAME = "%s.7z"
# How long the fetch of an archive may stay silent: `60` seconds.
FETCH_TIMEOUT_SECONDS = 60
# How long the image is once unpacked: `3758096384` bytes (3.5 GiB). It fits on every card sold as 4 GB, and holds
# the card's files and a system's disk, `kUnpackedBytes` (2012774400 bytes, in interface/admin-disks/known_systems.hpp)
# at most, after both FATs (fat_sectors()) take 512 MiB of it. The Imager writes the image as it is, and the kernel
# grows the partition to a larger card's end on its first start.
IMAGE_BYTES = 3758096384
# The size of a sector, in which the MBR counts: `512` bytes.
SECTOR_BYTES = 512
# Where the partition starts: `8192` sectors (4 MiB) in, where Raspberry Pi OS's boot partition starts too, so it
# lies on the erase blocks of every card.
PARTITION_START_SECTOR = 8192
# The sectors 32-bit sector numbers reach: `2^32`. A partition an MBR names ends before it, so the kernel grows the
# partition at most to its last sector (core/storage/card_partition.cpp, `kMbrReach`).
MBR_REACH_SECTORS = 1 << 32
# The sectors of a cluster: `64`, 32 KiB, the largest Microsoft's FAT specification (fatgen103) lets a volume have for
# every reader. Larger clusters keep the FAT short, and a disk image's reads cross fewer clusters.
CLUSTER_SECTORS = 64
# The FAT's copies: `2`, as every formatter writes them.
FAT_COPIES = 2
# The bytes of a FAT32 entry: `4`. The first two entries stand for no cluster.
FAT_ENTRY_BYTES = 4
FAT_RESERVED_ENTRIES = 2
# The fewest reserved sectors before the first FAT: `32`, room for the boot sector, the FSInfo sector and their
# backups, as Microsoft's formatter leaves.
MIN_RESERVED_SECTORS = 32
# The clusters start on a multiple of this many sectors from the partition's start: `8192` (4 MiB), as the partition
# does, so a cluster never straddles a card's erase block.
DATA_ALIGNMENT_SECTORS = 8192
# How the file system is laid out: the sectors of a cluster, and the sector its FAT reaches to.
Layout = collections.namedtuple("Layout", "cluster_sectors reach_sectors")
# The release's layout: CLUSTER_SECTORS a cluster, and a FAT that reaches as far as an MBR does.
LAYOUT = Layout(CLUSTER_SECTORS, MBR_REACH_SECTORS)
# The MBR's partition type for FAT32 addressed by LBA, which the Pi's firmware boots from.
FAT32_LBA = 0x0C
# The MBR's status byte of a partition nothing marks as active: the Pi's firmware does not read it.
INACTIVE = 0x00
# The CHS address of a partition past what CHS reaches, which tells a reader to use the LBA fields alone.
CHS_PAST_REACH = b"\xff\xff\xff"
# Where the MBR's disk signature, its first partition entry and its boot signature start, in bytes from the
# image's start.
DISK_ID_OFFSET = 440
PARTITION_ENTRY_OFFSET = 446
BOOT_SIGNATURE_OFFSET = 510
# An MBR partition entry: status, first CHS, type, last CHS, first sector, sector count.
PARTITION_ENTRY = struct.Struct("<B3sB3sII")
# The MBR's boot signature.
BOOT_SIGNATURE = b"\x55\xaa"
# The MBR's disk signature and the FAT's volume serial number: `0x50525653`, "PRVS". Both are the same in every
# image, so the same card always makes the same image.
DISK_ID = 0x50525653
# The FAT volume's label, which a computer shows for the card: at most 11 characters.
VOLUME_LABEL = "PREVIOUSLY"
# The heads and sectors per track the FAT's boot sector records, as for a disk of this size addressed by LBA; the Pi
# reads neither.
HEADS = 255
SECTORS_PER_TRACK = 63
# What mtools are given to reach the partition inside the image: the image's path, `@@`, and the partition's offset.
MTOOLS_IMAGE = "%s@@%d"
# The environment variable that keeps mtools from refusing a file system whose geometry is not a floppy's.
MTOOLS_SKIP_CHECK = "MTOOLS_SKIP_CHECK"
# The environment variable that gives mtools the time to write where it would write the time it runs, such as the
# volume label's, in whole seconds since 1970 (reproducible-builds.org's SOURCE_DATE_EPOCH).
SOURCE_DATE_EPOCH = "SOURCE_DATE_EPOCH"
# The xz preset the image is compressed with: `6`, xz's own default, which unpacks with little memory.
XZ_PRESET = 6
# How much of the image is read at once while it is compressed: `4194304` bytes (4 MiB).
CHUNK_BYTES = 4194304


class ImageError(Exception):
    """A step of making the image that failed, with a message for people."""


def partition_offset():
    """Where the partition starts, in bytes from the image's start."""
    return PARTITION_START_SECTOR * SECTOR_BYTES


def mbr(image_bytes):
    """The MBR of an image IMAGE_BYTES long: DISK_ID, one FAT32_LBA partition from PARTITION_START_SECTOR to the end,
    three empty entries and the boot signature, as the bytes from DISK_ID_OFFSET to the end of the first sector."""
    sectors = image_bytes // SECTOR_BYTES - PARTITION_START_SECTOR
    entry = PARTITION_ENTRY.pack(INACTIVE, CHS_PAST_REACH, FAT32_LBA, CHS_PAST_REACH, PARTITION_START_SECTOR, sectors)
    empty = bytes(PARTITION_ENTRY.size * 3)
    reserved = bytes(PARTITION_ENTRY_OFFSET - DISK_ID_OFFSET - struct.calcsize("<I"))
    return struct.pack("<I", DISK_ID) + reserved + entry + empty + BOOT_SIGNATURE


def fat_sectors(layout=LAYOUT):
    """The sectors of each FAT of LAYOUT, a Layout: entries for every cluster of the longest partition that ends
    before LAYOUT.reach_sectors from PARTITION_START_SECTOR."""
    clusters = (layout.reach_sectors - 1 - PARTITION_START_SECTOR) // layout.cluster_sectors + FAT_RESERVED_ENTRIES
    return -(-clusters * FAT_ENTRY_BYTES // SECTOR_BYTES)


def reserved_sectors(layout=LAYOUT):
    """The reserved sectors before the first FAT of LAYOUT: at least MIN_RESERVED_SECTORS, and as
    many more as start the clusters on a multiple of DATA_ALIGNMENT_SECTORS."""
    fats = FAT_COPIES * fat_sectors(layout)
    data_start = -(-(MIN_RESERVED_SECTORS + fats) // DATA_ALIGNMENT_SECTORS) * DATA_ALIGNMENT_SECTORS
    return data_start - fats


def newest_time(card):
    """The time the newest file or folder in the folder CARD was changed, in whole seconds since 1970."""
    times = [os.stat(os.path.join(parent, name)).st_mtime for parent, folders, files in os.walk(card)
             for name in folders + files]
    return int(max(times, default=0))


def mtools(arguments, epoch=None):
    """Runs the mtools command ARGUMENTS with MTOOLS_SKIP_CHECK set, and with EPOCH as SOURCE_DATE_EPOCH where it is
    given, and returns what it prints. Raises ImageError where it fails, with what it says on its standard error."""
    environment = dict(os.environ, **{MTOOLS_SKIP_CHECK: "1"})
    if epoch is not None:
        environment[SOURCE_DATE_EPOCH] = str(epoch)
    done = subprocess.run(arguments, env=environment, capture_output=True, text=True, check=False)
    if done.returncode != 0:
        raise ImageError("%s failed: %s" % (arguments[0], done.stderr.strip()))
    return done.stdout


def image_name(system):
    """The name a release gives the image of the system whose identifier is SYSTEM."""
    return IMAGE_NAME % system


def copy_entries(folder, target, epoch, below=""):
    """Copies every file and folder of the folder FOLDER into the folder BELOW of the file system mtools reach as
    TARGET, with their times, dating what mtools would date by the time it runs by EPOCH. A folder the file system has
    already gets the folder's entries added to it rather than a second copy."""
    present = {line.strip().lower() for line in mtools(["mdir", "-i", target, "-b", "::/" + below], epoch).splitlines()}
    for name in sorted(os.listdir(folder)):
        path = os.path.join(folder, name)
        inside = below + name
        if os.path.isdir(path) and ("::/" + inside).lower() in present:
            copy_entries(path, target, epoch, inside + "/")
        else:
            mtools(["mcopy", "-i", target, "-s", "-m", "-Q", path, "::/" + below], epoch)


def write_raw(card, raw, image_bytes=IMAGE_BYTES, layout=LAYOUT, system=None):
    """Writes the unpacked image of the card in the folder CARD to the file RAW, IMAGE_BYTES long: the MBR, the FAT32
    file system mformat makes in the partition, laid out as LAYOUT has it, with FAT_COPIES FATs of fat_sectors() and
    reserved_sectors() before them, and every file and folder of CARD copied into its root by mcopy, with their
    times. Where SYSTEM is given, the files and folders of that folder, a system's as card-system wrote them, join
    them, its folders' files in the card's folders of the same name. What mtools would date by the time it runs is
    dated by CARD's newest file (newest_time()), and SYSTEM's files are dated by it too, so the same card and system
    always make the same image. RAW starts sparse, so the space no file takes costs nothing on the Mac's disk."""
    offset = partition_offset()
    epoch = newest_time(card)
    with open(raw, "wb") as file:
        file.truncate(image_bytes)
        file.seek(DISK_ID_OFFSET)
        file.write(mbr(image_bytes))
    target = MTOOLS_IMAGE % (raw, offset)
    mtools(["mformat", "-i", target, "-F", "-T", str(image_bytes // SECTOR_BYTES - PARTITION_START_SECTOR),
            "-H", str(PARTITION_START_SECTOR), "-h", str(HEADS), "-s", str(SECTORS_PER_TRACK),
            "-c", str(layout.cluster_sectors), "-d", str(FAT_COPIES), "-L", str(fat_sectors(layout)),
            "-R", str(reserved_sectors(layout)),
            "-v", VOLUME_LABEL, "-N", "%08x" % DISK_ID, "::"], epoch)
    entries = [os.path.join(card, name) for name in sorted(os.listdir(card))]
    if not entries:
        raise ImageError("The card in %s is empty" % card)
    mtools(["mcopy", "-i", target, "-s", "-m", "-Q"] + entries + ["::/"], epoch)
    if system is not None:
        for parent, folders, files in os.walk(system):
            for name in folders + files:
                os.utime(os.path.join(parent, name), (epoch, epoch))
        copy_entries(system, target, epoch)


def compress(raw, image):
    """Writes the file RAW to IMAGE as xz, with XZ_PRESET and a CRC64 check, as the Imager unpacks it."""
    with open(raw, "rb") as source, lzma.open(image, "wb", format=lzma.FORMAT_XZ, check=lzma.CHECK_CRC64,
                                              preset=XZ_PRESET) as target:
        shutil.copyfileobj(source, target, CHUNK_BYTES)


def put_system(archive, system, folder, program=PROGRAM):
    """Puts the system whose identifier is SYSTEM into the folder FOLDER with PROGRAM (card-system): its disk and
    ROMs from the mirror's archive ARCHIVE and previous.cfg. Raises ImageError where PROGRAM is missing or fails."""
    if not os.access(program, os.X_OK):
        raise ImageError("No %s: make desktop builds it" % program)
    done = subprocess.run([program, archive, system, folder], capture_output=True, text=True, check=False)
    if done.returncode != 0:
        raise ImageError(done.stderr.strip() or "%s failed" % program)


def fetch_archive(system, folder):
    """The path of the archive of the system whose identifier is SYSTEM in the folder FOLDER, fetched from the own
    mirror (known_systems.mirror_archive()) where FOLDER does not hold it yet. card-system checks the archive's size
    and SHA-1. Raises ImageError where the fetch fails."""
    path = os.path.join(folder, ARCHIVE_NAME % system)
    if os.path.isfile(path):
        return path
    address = known_systems.mirror_archive(system)
    partial = path + ".part"
    try:
        with urllib.request.urlopen(address, timeout=FETCH_TIMEOUT_SECONDS) as answer, open(partial, "wb") as file:
            shutil.copyfileobj(answer, file, CHUNK_BYTES)
    except OSError as error:
        raise ImageError("Cannot fetch %s: %s" % (address, error)) from error
    os.replace(partial, path)
    return path


def make_image(card, image, archive, system, image_bytes=IMAGE_BYTES, layout=LAYOUT, program=PROGRAM):
    """Writes the compressed image of the card in the folder CARD with the system whose identifier is SYSTEM to
    IMAGE, unpacked IMAGE_BYTES long and laid out as LAYOUT has it: PROGRAM puts the system from its archive ARCHIVE
    into a folder (put_system()), and write_raw() copies the card and that folder in. The folder and the unpacked
    image lie in a folder of their own beside IMAGE while it is made, and go once it is compressed."""
    with tempfile.TemporaryDirectory(dir=os.path.dirname(os.path.abspath(image))) as folder:
        staged = os.path.join(folder, "system")
        put_system(archive, system, staged, program)
        raw = os.path.join(folder, "card.img")
        write_raw(card, raw, image_bytes, layout, staged)
        compress(raw, image)


def make_images(card, images, archives, image_bytes=IMAGE_BYTES, layout=LAYOUT, program=PROGRAM, systems=None):
    """Writes the image of the card in the folder CARD for each of SYSTEMS, the identifiers of known systems, all of
    known_systems.systems() unless given, into the folder IMAGES as image_name() names it (make_image()). The
    archives are taken from the folder ARCHIVES, fetched there first where it lacks one (fetch_archive()). The
    images are made side by side, as many as the Mac has cores, since compressing one keeps one core busy. Returns
    the images' paths in SYSTEMS' order."""
    systems = [identifier for identifier, _ in known_systems.systems()] if systems is None else systems
    paths = [fetch_archive(system, archives) for system in systems]
    images_made = [os.path.join(images, image_name(system)) for system in systems]
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, min(len(systems), os.cpu_count() or 1))) as pool:
        made = [pool.submit(make_image, card, image, archive, system, image_bytes, layout, program)
                for image, archive, system in zip(images_made, paths, systems)]
        for future in made:
            future.result()
    return images_made


def main(arguments):
    """Makes the images ARGUMENTS name (see the module's docstring) and says where they are."""
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(ARCHIVES_OPTION, metavar="FOLDER", help="where the systems' archives are kept")
    parser.add_argument("card", nargs="?", default=check_card.DEFAULT_FOLDER, metavar="CARD",
                        help="the staged card, build/card unless given")
    parser.add_argument("images", metavar="IMAGES", help="the folder the images go to")
    options = parser.parse_args(arguments)
    card = os.path.abspath(options.card)
    images = os.path.abspath(options.images)
    if not os.path.isdir(card):
        print("No card at " + card, file=sys.stderr)
        return 2
    os.makedirs(images, exist_ok=True)
    try:
        if options.archives is None:
            with tempfile.TemporaryDirectory() as fetched:
                made = make_images(card, images, fetched)
        else:
            archives = os.path.abspath(options.archives)
            os.makedirs(archives, exist_ok=True)
            made = make_images(card, images, archives)
    except ImageError as error:
        print(error, file=sys.stderr)
        return 1
    print("The images of %s are %s." % (card, ", ".join(made)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
