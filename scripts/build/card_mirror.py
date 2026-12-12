#!/usr/bin/env python3
"""Puts a release's card images on the own mirror, previous.li, and takes older releases' images off it.

The images hold NeXT software and ROMs, so they never become GitHub release assets; the Imager manifest, which holds
neither, stays one and points at them here (imager_manifest.py). release.py calls upload() for a new draft and
read_back() whenever it checks one. The layout is shared with Previously for Raspberry Pi OS (phranck/previously):
each flavor has a folder of its own under CARDS_FOLDER, a folder per release in it, and prunes only its own.

The mirror is a webspace reached over SFTP with lftp, as previous.li's own publication reaches it (its
.github/workflows/publish.yml). Its host key is pinned from previous.li's repository (KNOWN_HOSTS), so ssh refuses
any other host. The account is read from the login Keychain as the internet password labelled KEYCHAIN_LABEL: its
server, port and account are the SFTP address and user, its password goes to lftp through the environment
(LFTP_PASSWORD), so it stands in no command line and no file.

Needs lftp and ssh on the PATH, and gh signed in (for the host key and the latest release).
"""

import os
import re
import subprocess
import tempfile
import urllib.request

# The mirror's host, which serves the images over HTTPS.
MIRROR_HOST = "previous.li"
# The folder of this flavor's cards below the site's root, and above it on the webspace the folder that holds the
# site, as previous.li's publication uploads into it.
CARDS_FOLDER = "nextfiles/cards/bm"
SITE_FOLDER = "website"
# What stands before the release number in a release's folder: `v`, as in a release's tag.
RELEASE_PREFIX = "v"
# A release's folder, by its number, read back from a listing: RELEASE_PREFIX and three numbers.
RELEASE_FOLDER_PATTERN = re.compile(r"^v(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$")
# The address of an image, by the release's number and the image's name.
IMAGE_ADDRESS = "https://%s/%s/%s%s/%s"
# previous.li's repository, and the file in it that holds the webspace's host keys for ssh's known_hosts.
SITE_REPOSITORY = "phranck/previous.li"
KNOWN_HOSTS = ".github/known_hosts"
# The login Keychain's internet password that holds the SFTP account: its label.
KEYCHAIN_LABEL = "previous.li nextfiles SFTP"
# An attribute in what security prints for a Keychain item, such as `"srvr"<blob>="host"`.
KEYCHAIN_ATTRIBUTE = re.compile(r'^\s*"(\w{4})"<\w+>=(?:"(.*)"|(0x[0-9A-Fa-f]+)|(\d+))?')
# The environment variable lftp reads the password from with --env-password.
PASSWORD_VARIABLE = "LFTP_PASSWORD"
# The ssh lftp connects through: the pinned host keys only, no agent and no X11.
CONNECT_PROGRAM = "ssh -a -x -o StrictHostKeyChecking=yes -o UserKnownHostsFile=%s"
# How much of an image is read at once while it is read back: `4194304` bytes (4 MiB).
CHUNK_BYTES = 4194304
# How long a read back may stay silent: `60` seconds.
READ_TIMEOUT_SECONDS = 60


class MirrorError(Exception):
    """A step on the mirror that failed, with a message for people."""


def release_folder(release):
    """The folder of the release RELEASE's images below CARDS_FOLDER, such as `v0.3.0`."""
    return RELEASE_PREFIX + release


def image_address(release, name):
    """The address the image NAME of the release RELEASE is served at."""
    return IMAGE_ADDRESS % (MIRROR_HOST, CARDS_FOLDER, RELEASE_PREFIX, release, name)


def remote_folder(release=None):
    """The folder on the webspace that holds this flavor's cards, or the release RELEASE's images where given."""
    folder = SITE_FOLDER + "/" + CARDS_FOLDER
    return folder if release is None else folder + "/" + release_folder(release)


def keychain_account(text):
    """The SFTP address and user in TEXT, what `security find-internet-password` prints for the item: the address
    as `sftp://server:port`, the port left out where the item names none. Raises MirrorError where TEXT names no
    server or account."""
    attributes = {}
    for line in text.splitlines():
        match = KEYCHAIN_ATTRIBUTE.match(line)
        if match:
            attributes[match.group(1)] = match.group(2) or match.group(4) or ""
    server, user, port = attributes.get("srvr"), attributes.get("acct"), attributes.get("port", "0")
    if not server or not user:
        raise MirrorError("The Keychain's %r names no server or account" % KEYCHAIN_LABEL)
    return ("sftp://%s:%s" % (server, port) if port not in ("", "0") else "sftp://" + server), user


def account():
    """The SFTP address, user and password from the login Keychain (KEYCHAIN_LABEL). Raises MirrorError where it
    holds none."""
    found = subprocess.run(["security", "find-internet-password", "-l", KEYCHAIN_LABEL], capture_output=True,
                           text=True, check=False)
    password = subprocess.run(["security", "find-internet-password", "-l", KEYCHAIN_LABEL, "-w"],
                              capture_output=True, text=True, check=False)
    if found.returncode != 0 or password.returncode != 0:
        raise MirrorError("The login Keychain holds no internet password labelled %r" % KEYCHAIN_LABEL)
    address, user = keychain_account(found.stdout)
    return address, user, password.stdout.rstrip("\n")


def lftp(commands, known_hosts):
    """What lftp prints running COMMANDS, lftp commands each ending in `;`, on the mirror's account, through ssh
    with the host keys in the file KNOWN_HOSTS. Raises MirrorError where lftp fails."""
    address, user, password = account()
    script = "set cmd:fail-exit yes; set sftp:auto-confirm no; set sftp:connect-program '%s'; %s quit" % (
        CONNECT_PROGRAM % known_hosts, " ".join(commands))
    environment = dict(os.environ, **{PASSWORD_VARIABLE: password})
    done = subprocess.run(["lftp", "--env-password", "-u", user, address, "-e", script], env=environment,
                          capture_output=True, text=True, check=False)
    if done.returncode != 0:
        raise MirrorError("lftp failed: %s" % done.stderr.strip())
    return done.stdout


def fetch_known_hosts(folder):
    """Writes previous.li's KNOWN_HOSTS into the folder FOLDER and returns its path."""
    done = subprocess.run(["gh", "api", "-H", "Accept: application/vnd.github.raw",
                           "repos/%s/contents/%s" % (SITE_REPOSITORY, KNOWN_HOSTS)], capture_output=True, text=True,
                          check=False)
    if done.returncode != 0 or not done.stdout.strip():
        raise MirrorError("Cannot read %s of %s: %s" % (KNOWN_HOSTS, SITE_REPOSITORY, done.stderr.strip()))
    path = os.path.join(folder, "known_hosts")
    with open(path, "w", encoding="utf-8") as file:
        file.write(done.stdout)
    return path


def upload_commands(folder, names, release):
    """The lftp commands that put the files NAMES of the folder FOLDER into the release RELEASE's folder."""
    target = remote_folder(release)
    return ["mkdir -p -f %s;" % target] + ["put -O %s %s;" % (target, os.path.join(folder, name)) for name in names]


def to_prune(listing, keep):
    """The release folders in LISTING, the names lftp lists in this flavor's folder, that go: every one that is no
    release folder of KEEP, release numbers. Names that are no release folder are left alone."""
    kept = {release_folder(release) for release in keep if release}
    names = [name.strip().rstrip("/") for name in listing.splitlines()]
    return sorted(name for name in names if RELEASE_FOLDER_PATTERN.match(name) and name not in kept)


def upload(folder, names, release, keep):
    """Puts the images NAMES of the folder FOLDER on the mirror as the release RELEASE's, then removes every other
    release's folder of this flavor but those of KEEP, release numbers such as the latest published release's."""
    with tempfile.TemporaryDirectory() as scratch:
        known_hosts = fetch_known_hosts(scratch)
        lftp(upload_commands(folder, names, release), known_hosts)
        listing = lftp(["cls -1 %s/;" % remote_folder()], known_hosts)
        gone = to_prune(listing, set(keep) | {release})
        if gone:
            lftp(["rm -r -f %s/%s;" % (remote_folder(), name) for name in gone], known_hosts)


def read_back(names, release, folder):
    """Fetches the release RELEASE's images NAMES from the mirror into the folder FOLDER, so a check reads what the
    Imager will. Returns every image that cannot be fetched, as lines for people."""
    problems = []
    for name in names:
        address = image_address(release, name)
        try:
            with urllib.request.urlopen(address, timeout=READ_TIMEOUT_SECONDS) as answer, \
                    open(os.path.join(folder, name), "wb") as file:
                while chunk := answer.read(CHUNK_BYTES):
                    file.write(chunk)
        except OSError as error:
            problems.append("The mirror does not serve %s: %s" % (address, error))
    return problems
