"""Generate disposable test-only SD directory trees for one board, without devices or network."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import secrets
import subprocess
import tempfile

import boot_archive
import version as build_version


def run(*args, data=b""):
    """Read command output without putting any key material on the command line."""
    return subprocess.run(args, input=data, stdout=subprocess.PIPE, check=True).stdout


def kernel(board, folder, objects, version, pin=None):
    """Link to a private target. Keep the scheduler check and leave normal images alone."""
    name = f"previously-{board}"
    options = ["make", "-f", "scripts/build/kernel.mk", f"BOARD={board}", "PRVSLY_TEST_API=1",
               f"PRVSLY_VERSION={version}", f"TARGET={folder / name}", f"OBJ={objects}", "-j5"]
    if pin:
        options.append("PRVSLY_BOOT_PIN=" + pin)
    subprocess.run(options, check=True)
    data = (folder / (name + ".img")).read_bytes()
    if (b"/pvtest/public.der" in data) != bool(pin) or version.encode() not in data or (pin and pin.encode() not in data):
        raise ValueError("Unexpected kernel version or fixture transport")
    return data


def manifest(files):
    """SHA256SUMS in release order."""
    return "".join(f"{hashlib.sha256(data).hexdigest()}  {name}\n" for name, data in files.items()).encode()


def generate(board):
    """Create a two-step trial and a promotion-only control with off-card baselines."""
    revision = build_version.commit()
    if revision == build_version.UNKNOWN_COMMIT or revision.endswith(build_version.DIRTY_SUFFIX):
        raise ValueError("Commit tracked changes before building a device fixture")
    output = Path(tempfile.mkdtemp(prefix=f"trial-{board}-", dir="build"))
    stock = dict(boot_archive.files())
    command = f"network=ethernet enable_logging=file pvfixture={secrets.token_hex(16)}\n".encode()
    private = run("openssl", "ecparam", "-name", "prime256v1", "-genkey", "-noout")
    der = run("openssl", "pkey", "-pubout", "-outform", "DER", data=private)
    pin = hashlib.sha256(der + hashlib.sha256(stock["config.txt"]).digest() + hashlib.sha256(command).digest()).hexdigest()
    name = f"previously-{board}.img"
    with tempfile.TemporaryDirectory(dir=output) as work:
        folder = Path(work)
        objects = folder / "objects"
        # A separate target prevents reusing the candidate when stamps have equal timestamps.
        base = folder / "base"
        base.mkdir()
        stock[name] = kernel(board, base, objects, "9.0.0", pin)
        candidate = kernel(board, folder, objects, "9.0.1")
        if pin.encode() in candidate:
            raise ValueError("Fixture pin leaked into the normal test build")
        changed = stock["config.txt"].replace(b"boot_delay=0", b"boot_delay=1")
        if changed == stock["config.txt"]:
            raise ValueError("Stock configuration changed")
        boot_archive.write_members(folder, ((path, changed if path == "config.txt" else data)
                                            for path, data in stock.items() if path != name))
        assets = {name: candidate, boot_archive.NAME: (folder / boot_archive.NAME).read_bytes()}
        assets["SHA256SUMS"] = manifest(assets)
        with tempfile.NamedTemporaryFile(dir=work) as key:
            key.write(private)
            key.flush()
            assets["SHA256SUMS.sig"] = run("openssl", "dgst", "-sha256", "-sign", key.name, data=assets["SHA256SUMS"])
    if build_version.commit() != revision or any(revision.encode() not in image for image in (stock[name], candidate)):
        raise ValueError("Kernel revision changed during fixture generation")
    stock["cmdline.txt"] = command
    stock.update({"kernel/" + path: data for path, data in stock.items() if path.endswith((".dtb", ".dtbo"))})
    prefix = "https://github.com/phranck/previously-bm/releases/download/fixture/"
    entries = [{"name": path, "size": len(data), "browser_download_url": prefix + path} for path, data in assets.items()]
    for case, tag in (("promote", "v9.0.1"), ("reject", "v9.0.2")):
        files = dict(stock)
        files.update({"pvtest/" + path: data for path, data in assets.items()})
        files["pvtest/public.der"] = der
        files["pvtest/releases.json"] = json.dumps([{"tag_name": tag, "assets": entries}]).encode()
        files["pvtest/after.json"] = json.dumps([{"tag_name": "v9.0.1", "assets": entries}]).encode()
        for path, data in files.items():
            dest = output / case / path
            dest.parent.mkdir(parents=True, exist_ok=True)
            with dest.open("xb") as target:
                target.write(data)
        (output / (case + ".sha256")).write_bytes(manifest(files))
    (output / "pin").write_text(pin)
    return output


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--board", choices=("pi4", "pi5"), required=True)
    args = parser.parse_args()
    os.environ["PATH"] = run("make", "print-toolchain-bin").decode().strip() + os.pathsep + os.environ["PATH"]
    print(generate(args.board))
