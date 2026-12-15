"""Generate the admin host test's USTAR stream with the release writer, entirely offline."""

import sys
import tempfile
from pathlib import Path
from unittest.mock import patch

import boot_archive
import check_card
import fetch_firmware


def fixture():
    """Use the real card configuration, and deterministic binary data instead of downloaded firmware."""
    manifest = fetch_firmware.read_manifest()
    names = set(boot_archive.SOURCES)
    for board in check_card.BUILT_BOOT_FILES:
        names.update(check_card.boot_files(manifest, board))
    for name in sorted(names):
        data = (Path(check_card.ROOT) / "card/config.txt").read_bytes() if name == "config.txt" else name.encode() * 1000
        if name == "start4.elf":
            data += b"VC_BUILD_ID_VERSION: " + b"ab" * 20 + b" (clean)\0"
        yield name, data


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder, patch.object(boot_archive, "files", return_value=fixture()):
        boot_archive.write(folder)
        sys.stdout.buffer.write((Path(folder) / boot_archive.NAME).read_bytes())
