"""The boot files of a dual-board card, as one reproducible release asset.

Keep paths inside the archive. Existing Pis reject the entire SHA256SUMS
if even one name contains a slash (interface/admin-update/release_sums.cpp).
"""

import hashlib
import io
import re
import tarfile
from pathlib import Path

import check_card
import fetch_firmware

NAME = "previously-boot.tar"
# The settings and Circle's licence, as Makefile's PRVSLY_CARD_FILES stages them.
SOURCES = {"config.txt": "card/config.txt", "LICENSE.txt": "LICENSE"}


class BootError(Exception):
    """The release cannot carry the complete boot set."""


def files(card=None):
    """Read the checked card or, for a test build, the same inputs without making a release card."""
    root = Path(check_card.ROOT)
    manifest = fetch_firmware.read_manifest()
    pinned = {entry["card"]: entry for entry in manifest["files"] if entry.get("boards")}
    sources = {name: root / source for name, source in SOURCES.items()}
    for board, names in check_card.BUILT_BOOT_FILES.items():
        for name in names:
            sources[name] = root / "build" / board / "circle-stdlib/libs/circle/boot" / name
    for name in sorted(pinned.keys() | sources.keys()):
        if not re.fullmatch(r"(?:overlays/)?[a-zA-Z0-9][a-zA-Z0-9_.-]*", name):
            raise BootError("Invalid boot path: %s" % name)
        if card is not None:
            path = Path(card) / name
        elif name in pinned:
            path = Path(fetch_firmware.cached(manifest, pinned[name], fetch_firmware.default_cache()))
        else:
            path = sources[name]
        if path.is_symlink() or not path.is_file() or not path.stat().st_size:
            raise BootError("Missing, empty or linked boot file: %s" % path)
        data = path.read_bytes()
        if name in pinned and hashlib.sha256(data).hexdigest() != pinned[name]["sha256"]:
            raise BootError("Boot file differs from firmware.json: %s" % name)
        if card is not None and name in sources and data != sources[name].read_bytes():
            raise BootError("Boot file differs from %s: %s" % (sources[name], name))
        yield name, data


def write(folder, card=None):
    """Write regular files only, with fixed headers independent of build host and checkout times."""
    write_members(folder, files(card))


def write_members(folder, members):
    """Use the same archive encoding for the release and the offline trial."""
    buffer = io.BytesIO()
    with tarfile.open(fileobj=buffer, mode="w", format=tarfile.USTAR_FORMAT) as archive:
        for name, data in members:
            info = tarfile.TarInfo(name)
            info.size = len(data)
            archive.addfile(info, io.BytesIO(data))
    path = Path(folder) / NAME
    with path.open("xb") as target:
        target.write(buffer.getbuffer())
    if path.read_bytes() != buffer.getbuffer():
        raise BootError("Boot archive changed during staging")
