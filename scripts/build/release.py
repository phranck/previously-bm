#!/usr/bin/env python3
"""Cuts a release of Previously on GitHub: both kernels, their digests, the digests' signature, the Imager manifest
that lists a card image per known system and the script that opens the Imager with it. The images themselves go to
the own mirror on previous.li (card_mirror.py), since they hold NeXT software and ROMs.

    python3 scripts/build/release.py --notes-file FILE
    python3 scripts/build/release.py --publish
    python3 scripts/build/release.py --prerelease VERSION --notes-file FILE
    python3 scripts/build/release.py --delete-prerelease VERSION
    python3 scripts/build/release.py --create-key

With --notes-file it makes the card with "make card", which runs every test and ends with
check_card.py --release, and checks the card that way once more itself, so no release carries a test build or
the NeXT agent of the test Pis (#587). It writes SHA256SUMS over the two kernels, signs it with the release key
from the Mac's Keychain as SHA256SUMS.sig, makes the card's image for Raspberry Pi Imager once for each known system,
each holding its system's disk, the ROMs and previous.cfg (card_image.py, with the archives kept in ARCHIVES_FOLDER),
and the manifest that lists them (imager_manifest.py), copies the one-line install (INSTALL_SCRIPT) beside them,
puts the images on the mirror (card_mirror.upload(), which keeps the latest published release's images and removes
older ones), and creates the draft release v<RELEASE> (version.py) on phranck/previously-bm at the checked-out
commit, with the other files (ASSET_NAMES) and FILE as its body, followed by a table of the release's parts
(parts_table()): the product, the Cockpit and the Web Admin, each with its number and whether it changed since the
release before. It refuses a commit whose Web Admin pin is not the commit of the tag of the Web Admin's number
(pin_problem()). It then downloads them again, and the images from the mirror, compares the kernels with
SHA256SUMS, checks the signature with the public key in the kernel's source (RELEASE_KEY_SOURCE), and checks that
the manifest names each image on the mirror with its sizes and digest. The release stays a draft. PRVSLY_ROMS and
PRVSLY_DISK must be set, so make card leaves none of the desktop simulator's tests out.

--publish checks the draft v<RELEASE> the same way, from a fresh download, and publishes it only when every
check passes and its commit is on main. Nothing else publishes a release.

--prerelease VERSION publishes the test release vVERSION as a prerelease, which only a Pi running a test build
reads (#648): VERSION is a release number with a suffix, such as 0.2.1-test, so it never takes the tag of a
release. It builds both kernels as test builds that report VERSION (make pi4 pi5 PRVSLY_TEST_API=1
PRVSLY_VERSION=VERSION), signs SHA256SUMS over them with the release key, and publishes them with FILE as the body
(PRERELEASE_ASSET_NAMES; no card image, since a card never has a test build). It then downloads them again and
checks them as a draft is checked. --delete-prerelease VERSION deletes that prerelease and its tag; it refuses a
VERSION without a suffix, so it never deletes a release.

--create-key makes the release key pair once: an ECDSA key on the curve P-256, whose private half goes into the
login Keychain as the generic password KEYCHAIN_SERVICE and nowhere else, and whose public half it prints as the
bytes of kReleaseKey for RELEASE_KEY_SOURCE. It refuses where the Keychain already holds the key.

Needs openssl, gh, mtools and lftp on the PATH, gh signed in to an account that may write releases of
phranck/previously-bm, and the mirror's SFTP account in ~/.secrets (card_mirror.py).
Only Python's standard library is needed (docs/adr/0008). docs/releasing.md says how a release is cut.
"""

import base64
import os
import re
import subprocess
import sys
import tempfile

import card_image
import card_mirror
import check_card
import imager_manifest
import known_systems
import version
from pinned import sha256_of

# The repository whose releases the Pis read (#648).
REPOSITORY = "phranck/previously-bm"
# What stands before the release number in a release's tag: `v`, so 0.2.0 is tagged `v0.2.0`.
TAG_PREFIX = "v"
# A release's title, with the release number: "Previously 0.2.0", as phranck/previously's releases are titled.
TITLE = "Previously %s"
# The file of the kernels' digests, one line a kernel, which the Pi reads (#648).
SUMS_NAME = "SHA256SUMS"
# The file of SUMS_NAME's signature: ECDSA over SHA-256 of SUMS_NAME's bytes, DER-encoded as mbed TLS reads it.
SIGNATURE_NAME = "SHA256SUMS.sig"
# The kernels a release carries, by their names on the card (check_card.KERNELS).
KERNEL_NAMES = sorted(check_card.KERNELS)
# The script that opens Raspberry Pi Imager with the manifest and installs the Imager where it is missing (#824): its
# path in the repository and its name in a release, whose latest one is the address the one-line install fetches.
INSTALL_SCRIPT = os.path.join(check_card.ROOT, "scripts", "install", "install.sh")
INSTALL_SCRIPT_NAME = "install.sh"
# The card image per known system, which Raspberry Pi Imager writes a new card from (#558, #778, #832). They lie on
# the mirror (card_mirror.py), never among a release's files.
IMAGE_NAMES = [card_image.image_name(system) for system, _ in known_systems.systems()]
# Every file a release carries, which nothing else may join: the kernels, SUMS_NAME and SIGNATURE_NAME, which a Pi
# updates itself from (#648), the manifest that lists the images on the mirror, and INSTALL_SCRIPT_NAME, which opens
# the Imager with that manifest.
ASSET_NAMES = sorted(KERNEL_NAMES + [SUMS_NAME, SIGNATURE_NAME, imager_manifest.MANIFEST_NAME, INSTALL_SCRIPT_NAME])
# Every file a test prerelease carries: the kernels, SUMS_NAME and SIGNATURE_NAME, which a test Pi updates itself
# from; no card image and no manifest, since a card never has a test build.
PRERELEASE_ASSET_NAMES = sorted(KERNEL_NAMES + [SUMS_NAME, SIGNATURE_NAME])
# A test prerelease's version: a release number and a suffix of 1 to 32 letters, digits, dots or hyphens, such as
# 0.2.1-test, as the kernel reads a version (interface/admin-update/release_version.hpp), so it never names a release.
PRERELEASE_VERSION_PATTERN = re.compile(r"^(0|[1-9][0-9]{0,8})\.(0|[1-9][0-9]{0,8})\.(0|[1-9][0-9]{0,8})-[A-Za-z0-9.-]{1,32}$")
# Where make leaves a board's kernel: build/<board>/<the kernel's name> (scripts/build/kernel.mk).
BUILD_FOLDER = os.path.join(check_card.ROOT, "build")
# Where the systems' archives from the mirror are kept between releases, so a release fetches only what changed.
ARCHIVES_FOLDER = os.path.join(BUILD_FOLDER, "system-archives")
# A line of SUMS_NAME, as sha256sum writes it in text mode: the digest as hex, two spaces, the file's name.
SUMS_LINE = "%s  %s\n"
# A line of SUMS_NAME, read: 64 lowercase hex digits, two spaces, a name without a slash or a space.
SUMS_LINE_PATTERN = re.compile(r"^([0-9a-f]{64})  ([^/\s]+)$")

# The generic password in the login Keychain that holds the release key's private half, as the base64 of its
# PKCS #8 DER form: its service, its account and the label Keychain Access shows.
KEYCHAIN_SERVICE = "previously-bm-release-signing-key"
KEYCHAIN_ACCOUNT = "previously-bm"
KEYCHAIN_LABEL = "previously-bm release signing key (ECDSA P-256)"
# The curve of the release key, by OpenSSL's name, which mbed TLS calls MBEDTLS_ECP_DP_SECP256R1.
KEY_CURVE = "P-256"
# The header that holds the release key's public half as kReleaseKey, read by the kernel (#648) and by this script.
RELEASE_KEY_SOURCE = os.path.join(check_card.ROOT, "interface", "admin-kernel", "release_key.hpp")
# kReleaseKey's bytes in RELEASE_KEY_SOURCE: everything between the braces after its name.
RELEASE_KEY_PATTERN = re.compile(r"\bkReleaseKey\s*\{([^}]*)\}")
# One byte of kReleaseKey, as `0x3a`.
RELEASE_KEY_BYTE = re.compile(r"0x([0-9a-fA-F]{2})")
# Bytes of kReleaseKey on one line of RELEASE_KEY_SOURCE, as --create-key prints them.
RELEASE_KEY_BYTES_PER_LINE = 12
# The PEM armor of a public and of a private key, around their DER form in base64.
PUBLIC_PEM = "-----BEGIN PUBLIC KEY-----\n%s\n-----END PUBLIC KEY-----\n"
PRIVATE_PEM = "-----BEGIN PRIVATE KEY-----\n%s\n-----END PRIVATE KEY-----\n"
# The width of a PEM line of base64.
PEM_LINE = 64
# What openssl reads a key from when the key comes through its standard input, so it never lies on disk.
STANDARD_INPUT = "/dev/stdin"

# The environment variables make card needs for the desktop simulator's tests, which a release runs all of.
TEST_INPUTS = ["PRVSLY_ROMS", "PRVSLY_DISK"]
# The name the notes with the parts table are written to, in a folder of their own beside the staged release.
NOTES_NAME = "notes.md"
# The option that creates a draft, with the file its body is read from.
NOTES_OPTION = "--notes-file"
# The option that publishes the draft.
PUBLISH_OPTION = "--publish"
# The option that makes the key pair.
CREATE_KEY_OPTION = "--create-key"
# The option that publishes a test prerelease, with its version.
PRERELEASE_OPTION = "--prerelease"
# The option that deletes a test prerelease and its tag, with its version.
DELETE_PRERELEASE_OPTION = "--delete-prerelease"
# The parts a release's notes list after the product (parts_table()), by the names a person reads on the Cockpit's
# Info panel and in the admin's About panel.
COCKPIT_PART = "Cockpit"
WEB_ADMIN_PART = "Web Admin"
# The Web Admin's submodule, and the file in it that holds its release (previously-admin's README).
ADMIN_SUBMODULE = "previously-admin"
INTERFACE_VERSION_FILE = "interface/version.js"
# The interface's release in INTERFACE_VERSION_FILE.
INTERFACE_VERSION_PATTERN = re.compile(r'^export const INTERFACE_VERSION = "([^"]*)";$', re.MULTILINE)
# The version file this script reads at a commit, by its path in the repository.
VERSION_FILE = "scripts/build/version.py"
# A value of version.py, by its name: NAME = "value" at the start of a line.
VERSION_VALUE = r'^%s = "([^"]*)"$'
# The names in version.py of the product's release and of the Cockpit's.
RELEASE_NAMES = ("RELEASE", "COCKPIT_RELEASE")
# A release's tag: TAG_PREFIX and three numbers, with no suffix.
RELEASE_TAG_PATTERN = re.compile(r"^v(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$")
# The words of the parts table's last column (parts_table()).
CHANGED = "changed"
UNCHANGED = "unchanged"
NEW = "new"
# The remote and the branch a published release's commit must be on.
REMOTE = "origin"
MAIN_BRANCH = "main"


class ReleaseError(Exception):
    """A step of a release that failed, with a message for people."""


def tag(release=version.RELEASE):
    """The tag of the release RELEASE: TAG_PREFIX before the number, as `v0.2.0`."""
    return TAG_PREFIX + release


def version_value(text, name):
    """The value NAME has in TEXT, the content of version.py at some commit; None where it has none."""
    match = re.search(VERSION_VALUE % name, text, re.MULTILINE)
    return match.group(1) if match else None


def version_numbers(text):
    """The product's release and the Cockpit's release in TEXT, the content of version.py at some commit, each
    None where that version.py has none."""
    return tuple(version_value(text, name) for name in RELEASE_NAMES)


def interface_number(text):
    """The Web Admin's release in TEXT, the content of INTERFACE_VERSION_FILE; None for no TEXT or one
    without it."""
    match = INTERFACE_VERSION_PATTERN.search(text) if text is not None else None
    return match.group(1) if match else None


def file_at(folder, commit, path):
    """The text of PATH at COMMIT in the repository at FOLDER; None where COMMIT has no such file. Raises
    ReleaseError where the repository lacks COMMIT."""
    if subprocess.run(["git", "-C", folder, "cat-file", "-e", commit + "^{commit}"], capture_output=True,
                      check=False).returncode != 0:
        raise ReleaseError("%s has no commit %s" % (folder, commit))
    done = subprocess.run(["git", "-C", folder, "show", "%s:%s" % (commit, path)], capture_output=True, text=True,
                          check=False)
    return done.stdout if done.returncode == 0 else None


def admin_pin(commit):
    """The full hash of the Web Admin's commit that COMMIT pins as ADMIN_SUBMODULE; None where it pins none."""
    pinned = subprocess.run(["git", "-C", check_card.ROOT, "rev-parse", "--verify", "--quiet",
                             "%s:%s" % (commit, ADMIN_SUBMODULE)], capture_output=True, text=True, check=False)
    return pinned.stdout.strip() if pinned.returncode == 0 else None


def parts(commit):
    """The release's parts at COMMIT, as pairs of a name and a number, the number None where COMMIT has none: the
    product (version.PRODUCT's name, whatever COMMIT calls it), COCKPIT_PART and WEB_ADMIN_PART, the last read from
    the Web Admin's commit COMMIT pins, and None where COMMIT pins none."""
    product_release, cockpit_release = version_numbers(file_at(check_card.ROOT, commit, VERSION_FILE) or "")
    pinned = admin_pin(commit)
    interface = None
    if pinned is not None:
        interface = interface_number(file_at(os.path.join(check_card.ROOT, ADMIN_SUBMODULE), pinned,
                                             INTERFACE_VERSION_FILE))
    return [(version.PRODUCT, product_release), (COCKPIT_PART, cockpit_release), (WEB_ADMIN_PART, interface)]


def pin_problem(folder, pinned, number):
    """Why the Web Admin's commit PINNED in the repository at FOLDER is no release of NUMBER, the number its
    INTERFACE_VERSION_FILE holds, as a line for people; None where PINNED is the commit of its tag v<NUMBER>. A pin
    moved past that tag carries changes the number does not name, so the parts table would call them unchanged."""
    expected = tag(number)
    found = subprocess.run(["git", "-C", folder, "rev-parse", "--verify", "--quiet", expected + "^{commit}"],
                           capture_output=True, text=True, check=False)
    if found.returncode != 0:
        return "%s has no tag %s for the Web Admin %s it pins (fetch its tags, or tag the pinned commit)" % (
            ADMIN_SUBMODULE, expected, number)
    if found.stdout.strip() != pinned:
        return "The Web Admin's pin %s is not its tag %s (%s): number and tag the changes, then pin the tag" % (
            pinned, expected, found.stdout.strip())
    return None


def previous_release(tags, release=version.RELEASE):
    """The highest of the release tags among TAGS below RELEASE, such as `v0.2.0`; None where there is none. A
    prerelease's tag is no release tag."""
    below = [(tuple(int(number) for number in match.groups()), name) for name in tags
             for match in [RELEASE_TAG_PATTERN.match(name)] if match]
    number = tuple(int(part) for part in release.split("."))
    below = [pair for pair in below if pair[0] < number]
    return max(below)[1] if below else None


def parts_table(now, before, before_tag):
    """The Markdown table of the parts NOW, pairs of a name and a number as parts() gives them, each with whether
    it is CHANGED, UNCHANGED or NEW against the parts BEFORE at the release tagged BEFORE_TAG. NEW is a part
    BEFORE has no number for. Without BEFORE_TAG, a first release, the table has no such column."""
    if before_tag is None:
        rows = ["| Part | Version |", "| --- | --- |"] + ["| %s | %s |" % part for part in now]
    else:
        rows = ["| Part | Version | Since %s |" % before_tag, "| --- | --- | --- |"]
        for (name, number), (_, earlier) in zip(now, before):
            rows.append("| %s | %s | %s |" % (name, number, NEW if earlier is None else
                                                UNCHANGED if earlier == number else CHANGED))
    return "\n".join(rows) + "\n"


def notes_with_parts(notes, table):
    """The release's notes NOTES with the parts table TABLE after them, a blank line between."""
    return notes.rstrip("\n") + "\n\n" + table


def release_notes(notes_file):
    """The text of NOTES_FILE with the table of the parts at HEAD against the release before (parts_table()).
    Raises ReleaseError where HEAD lacks a part's number or pins a Web Admin off its number's tag (pin_problem())."""
    with open(notes_file, encoding="utf-8") as file:
        notes = file.read()
    now = parts("HEAD")
    missing = [name for name, number in now if number is None]
    if missing:
        raise ReleaseError("HEAD has no number for %s" % ", ".join(missing))
    problem = pin_problem(os.path.join(check_card.ROOT, ADMIN_SUBMODULE), admin_pin("HEAD"), dict(now)[WEB_ADMIN_PART])
    if problem:
        raise ReleaseError(problem)
    tags = run(["git", "-C", check_card.ROOT, "tag", "--merged", "HEAD", "--list", TAG_PREFIX + "*"]).split()
    before_tag = previous_release(tags)
    before = parts(before_tag) if before_tag else None
    return notes_with_parts(notes, parts_table(now, before, before_tag))


def sums_text(folder, names):
    """The text of SUMS_NAME over the files NAMES in FOLDER, a SUMS_LINE each, in the order of NAMES."""
    return "".join(SUMS_LINE % (sha256_of(os.path.join(folder, name)), name) for name in names)


def read_sums(text):
    """The digests TEXT, a SUMS_NAME, lists, as a dict from each file's name to its digest. Raises ReleaseError on
    a line that isn't a SUMS_LINE and on a name listed twice."""
    digests = {}
    for line in text.splitlines():
        match = SUMS_LINE_PATTERN.match(line)
        if not match:
            raise ReleaseError("%s has a line that is not a digest and a name: %r" % (SUMS_NAME, line))
        digest, name = match.groups()
        if name in digests:
            raise ReleaseError("%s lists %s twice" % (SUMS_NAME, name))
        digests[name] = digest
    return digests


def sums_problems(folder, text, names):
    """Every way the files NAMES in FOLDER differ from the SUMS_NAME TEXT, as lines for people: a file it doesn't
    list or lists with another digest, and a name it lists that isn't one of NAMES."""
    try:
        digests = read_sums(text)
    except ReleaseError as error:
        return [str(error)]
    problems = []
    for name in names:
        if name not in digests:
            problems.append("%s does not list %s" % (SUMS_NAME, name))
        elif sha256_of(os.path.join(folder, name)) != digests[name]:
            problems.append("%s is not the file %s lists" % (name, SUMS_NAME))
    problems.extend("%s lists %s, which a release does not carry" % (SUMS_NAME, name)
                    for name in sorted(set(digests) - set(names)))
    return problems


def openssl(arguments, given=b""):
    """What openssl ARGUMENTS writes to its standard output, given GIVEN on its standard input. Raises
    ReleaseError where it fails, with what it says on its standard error, which never holds a key."""
    done = subprocess.run(["openssl"] + arguments, input=given, capture_output=True, check=False)
    if done.returncode != 0:
        raise ReleaseError("openssl %s failed: %s" % (arguments[0], done.stderr.decode(errors="replace").strip()))
    return done.stdout


def pem(armor, der):
    """The key DER in the PEM ARMOR (PUBLIC_PEM or PRIVATE_PEM), its base64 in lines of PEM_LINE."""
    text = base64.b64encode(der).decode()
    return (armor % "\n".join(text[start:start + PEM_LINE] for start in range(0, len(text), PEM_LINE))).encode()


def new_private_key():
    """A new ECDSA private key on KEY_CURVE, as PKCS #8 DER, made in memory. The curve is named by its OID, as
    mbed TLS reads it, and not spelled out in parameters, which LibreSSL writes otherwise. LibreSSL also writes
    the key as SEC 1, so pkcs8 turns it into PKCS #8 in every case."""
    made = openssl(["genpkey", "-algorithm", "EC", "-pkeyopt", "ec_paramgen_curve:" + KEY_CURVE,
                    "-pkeyopt", "ec_param_enc:named_curve", "-outform", "DER"])
    return openssl(["pkcs8", "-topk8", "-nocrypt", "-inform", "DER", "-in", STANDARD_INPUT, "-outform", "DER"], made)


def public_key_of(private_der):
    """The public half of the private key PRIVATE_DER (PKCS #8 DER) as DER SubjectPublicKeyInfo."""
    return openssl(["pkey", "-inform", "DER", "-in", STANDARD_INPUT, "-pubout", "-outform", "DER"], private_der)


def sign(path, private_der):
    """The signature of the file at PATH with the private key PRIVATE_DER (PKCS #8 DER): ECDSA over its SHA-256,
    DER-encoded. The key reaches openssl through a pipe and never a file."""
    return openssl(["dgst", "-sha256", "-sign", STANDARD_INPUT, path], pem(PRIVATE_PEM, private_der))


def verifies(path, signature_path, public_der):
    """True if the signature at SIGNATURE_PATH is one of the file at PATH by the public key PUBLIC_DER (DER
    SubjectPublicKeyInfo), as sign() makes it."""
    done = subprocess.run(["openssl", "dgst", "-sha256", "-verify", STANDARD_INPUT, "-signature", signature_path, path],
                          input=pem(PUBLIC_PEM, public_der), capture_output=True, check=False)
    return done.returncode == 0


def release_key(text):
    """The bytes of kReleaseKey in TEXT, the content of RELEASE_KEY_SOURCE. Raises ReleaseError where TEXT has
    none."""
    match = RELEASE_KEY_PATTERN.search(text)
    if not match:
        raise ReleaseError("No kReleaseKey in " + RELEASE_KEY_SOURCE)
    return bytes(int(byte, 16) for byte in RELEASE_KEY_BYTE.findall(match.group(1)))


def release_key_lines(der):
    """The bytes DER as the lines of kReleaseKey's initializer: RELEASE_KEY_BYTES_PER_LINE `0x3a,` a line."""
    return "\n".join(" ".join("0x%02x," % byte for byte in der[start:start + RELEASE_KEY_BYTES_PER_LINE])
                     for start in range(0, len(der), RELEASE_KEY_BYTES_PER_LINE))


def run(arguments, given=None):
    """What the command ARGUMENTS writes to its standard output, as text, given GIVEN as text on its standard
    input. Raises ReleaseError where it fails, with what it says on its standard error."""
    done = subprocess.run(arguments, input=given, capture_output=True, text=True, check=False)
    if done.returncode != 0:
        raise ReleaseError("%s failed: %s" % (" ".join(arguments[:3]), done.stderr.strip()))
    return done.stdout


def keychain_holds_key():
    """True if the login Keychain holds the generic password KEYCHAIN_SERVICE."""
    done = subprocess.run(["security", "find-generic-password", "-s", KEYCHAIN_SERVICE, "-a", KEYCHAIN_ACCOUNT],
                          capture_output=True, check=False)
    return done.returncode == 0


def keychain_key():
    """The release key's private half from the login Keychain, as PKCS #8 DER. Raises ReleaseError where the
    Keychain doesn't hold it."""
    if not keychain_holds_key():
        raise ReleaseError("The login Keychain holds no %s (python3 scripts/build/release.py %s makes it)"
                           % (KEYCHAIN_SERVICE, CREATE_KEY_OPTION))
    stored = run(["security", "find-generic-password", "-s", KEYCHAIN_SERVICE, "-a", KEYCHAIN_ACCOUNT, "-w"])
    return base64.b64decode(stored.strip(), validate=True)


def create_key():
    """Makes the release key pair, puts its private half into the login Keychain and returns its public half as
    DER. The private half goes to security's interactive mode through its standard input, so it never stands in
    a command line, and the item is read back before this returns. Raises ReleaseError where the Keychain holds
    the key already, since a second key would leave every Pi unable to check a release."""
    if keychain_holds_key():
        raise ReleaseError("The login Keychain holds %s already" % KEYCHAIN_SERVICE)
    private_der = new_private_key()
    command = 'add-generic-password -s %s -a %s -l "%s" -D "release signing key" -w %s\n' % (
        KEYCHAIN_SERVICE, KEYCHAIN_ACCOUNT, KEYCHAIN_LABEL, base64.b64encode(private_der).decode())
    run(["security", "-i"], command)
    if keychain_key() != private_der:
        raise ReleaseError("The Keychain's %s is not the key just made" % KEYCHAIN_SERVICE)
    return public_key_of(private_der)


def gh(arguments):
    """What gh ARGUMENTS, on REPOSITORY, writes to its standard output."""
    return run(["gh"] + arguments + ["--repo", REPOSITORY])


def release_exists(name):
    """True if REPOSITORY has a release, draft or not, tagged NAME."""
    done = subprocess.run(["gh", "release", "view", name, "--repo", REPOSITORY], capture_output=True, check=False)
    return done.returncode == 0


def make_card():
    """Makes the card with make card, which ends with check_card.py --release, and checks it that way once more.
    Raises ReleaseError where a test input is unset, make fails, or the card has a problem."""
    missing = [name for name in TEST_INPUTS if not os.environ.get(name)]
    if missing:
        raise ReleaseError("Set %s: a release runs every test of make card" % " and ".join(missing))
    if subprocess.run(["make", "-C", check_card.ROOT, "card"], check=False).returncode != 0:
        raise ReleaseError("make card failed")
    problems = check_card.check(check_card.DEFAULT_FOLDER, release=True)
    if problems:
        raise ReleaseError("The card is no release:\n" + "\n".join(problems))


def stage(folder, images, private_der):
    """Puts the release's files into FOLDER: the card's kernels, SUMS_NAME over them, its signature SIGNATURE_NAME
    by PRIVATE_DER, the Imager manifest and INSTALL_SCRIPT as INSTALL_SCRIPT_NAME; and the card's image for each
    known system, which the manifest lists, into the folder IMAGES."""
    copies = [(os.path.join(check_card.DEFAULT_FOLDER, name), name) for name in KERNEL_NAMES]
    for source, name in copies + [(INSTALL_SCRIPT, INSTALL_SCRIPT_NAME)]:
        with open(source, "rb") as original, open(os.path.join(folder, name), "wb") as copy:
            copy.write(original.read())
    sums = os.path.join(folder, SUMS_NAME)
    with open(sums, "w", encoding="ascii", newline="") as file:
        file.write(sums_text(folder, KERNEL_NAMES))
    with open(os.path.join(folder, SIGNATURE_NAME), "wb") as file:
        file.write(sign(sums, private_der))
    os.makedirs(ARCHIVES_FOLDER, exist_ok=True)
    card_image.make_images(check_card.DEFAULT_FOLDER, images, ARCHIVES_FOLDER)
    imager_manifest.write_manifest(images, os.path.join(folder, imager_manifest.MANIFEST_NAME))


def folder_problems(folder, public_der, names=ASSET_NAMES, images=None):
    """Every way the release's files in FOLDER fail: SUMS_NAME not matching the kernels, a signature that
    PUBLIC_DER doesn't verify, a manifest that doesn't name the images in the folder IMAGES as they are, or a file
    missing or added. NAMES are the files the release carries: ASSET_NAMES, or PRERELEASE_ASSET_NAMES, which has no
    manifest and so needs no IMAGES."""
    present = sorted(os.listdir(folder))
    if present != names:
        return ["The release carries %s, not %s" % (", ".join(present), ", ".join(names))]
    sums = os.path.join(folder, SUMS_NAME)
    with open(sums, encoding="ascii") as file:
        problems = sums_problems(folder, file.read(), KERNEL_NAMES)
    if not verifies(sums, os.path.join(folder, SIGNATURE_NAME), public_der):
        problems.append("%s is no signature of %s by kReleaseKey (%s)"
                        % (SIGNATURE_NAME, SUMS_NAME, os.path.relpath(RELEASE_KEY_SOURCE, check_card.ROOT)))
    if imager_manifest.MANIFEST_NAME in names:
        present = sorted(os.listdir(images)) if images is not None else []
        if present != sorted(IMAGE_NAMES):
            return problems + ["The images are %s, not %s" % (", ".join(present), ", ".join(sorted(IMAGE_NAMES)))]
        problems.extend(imager_manifest.problems(os.path.join(folder, imager_manifest.MANIFEST_NAME), images))
    return problems


def kernel_source_key():
    """kReleaseKey from RELEASE_KEY_SOURCE."""
    with open(RELEASE_KEY_SOURCE, encoding="utf-8") as source:
        return release_key(source.read())


def check_draft(name, names=ASSET_NAMES, release=version.RELEASE):
    """Downloads the files of the release NAME into a folder of their own, and the images of the release RELEASE
    from the mirror into another where NAMES has the manifest, and raises ReleaseError with every problem
    folder_problems() finds there, for a release that carries NAMES."""
    with tempfile.TemporaryDirectory() as folder, tempfile.TemporaryDirectory() as images:
        gh(["release", "download", name, "--dir", folder])
        problems = []
        if imager_manifest.MANIFEST_NAME in names:
            problems = card_mirror.read_back(IMAGE_NAMES, release, images)
        problems += folder_problems(folder, kernel_source_key(), names, images)
    if problems:
        raise ReleaseError("The release %s does not read back:\n%s" % (name, "\n".join(problems)))


def draft(notes_file):
    """Makes the card, stages its release, checks it, creates the draft with NOTES_FILE as its body and checks
    the draft's files read back. Returns the draft's address."""
    name = tag()
    if release_exists(name):
        raise ReleaseError("A release %s exists already" % name)
    notes = release_notes(notes_file)
    private_der = signing_key()
    public_der = kernel_source_key()
    make_card()
    commit = run(["git", "-C", check_card.ROOT, "rev-parse", "HEAD"]).strip()
    with tempfile.TemporaryDirectory() as folder, tempfile.TemporaryDirectory() as written, \
            tempfile.TemporaryDirectory(dir=BUILD_FOLDER) as images:
        stage(folder, images, private_der)
        problems = folder_problems(folder, public_der, images=images)
        if problems:
            raise ReleaseError("The staged release fails its own check:\n" + "\n".join(problems))
        card_mirror.upload(images, IMAGE_NAMES, version.RELEASE, [latest_release()])
        body = os.path.join(written, NOTES_NAME)
        with open(body, "w", encoding="utf-8") as file:
            file.write(notes)
        address = gh(["release", "create", name, "--draft", "--target", commit, "--title", TITLE % version.RELEASE,
                      "--notes-file", body] + [os.path.join(folder, asset) for asset in ASSET_NAMES]).strip()
    check_draft(name)
    return address


def latest_release():
    """The number of REPOSITORY's latest published release, such as `0.2.2`; None where it has none."""
    done = subprocess.run(["gh", "release", "view", "--repo", REPOSITORY, "--json", "tagName", "--jq", ".tagName"],
                          capture_output=True, text=True, check=False)
    found = done.stdout.strip() if done.returncode == 0 else ""
    return found[len(TAG_PREFIX):] if RELEASE_TAG_PATTERN.match(found) else None


def prerelease_version(text):
    """TEXT, where it is a test prerelease's version (PRERELEASE_VERSION_PATTERN). Raises ReleaseError otherwise."""
    if not PRERELEASE_VERSION_PATTERN.match(text):
        raise ReleaseError("%r is no test prerelease's version, such as 0.2.1-test: a release number with a suffix"
                           % text)
    return text


def signing_key():
    """The release key's private half from the Keychain, once it is the half of kReleaseKey."""
    private_der = keychain_key()
    if public_key_of(private_der) != kernel_source_key():
        raise ReleaseError("The Keychain's key is not the one kReleaseKey holds")
    return private_der


def prerelease(release, notes_file):
    """Builds both kernels as test builds reporting RELEASE, a test prerelease's version, signs their digests,
    publishes them as the prerelease tag(RELEASE) with NOTES_FILE as its body, and checks they read back. Returns
    its address."""
    name = tag(prerelease_version(release))
    if release_exists(name):
        raise ReleaseError("A release %s exists already" % name)
    private_der = signing_key()
    boards = [check_card.KERNELS[kernel] for kernel in KERNEL_NAMES]
    built = subprocess.run(["make", "-C", check_card.ROOT] + boards + ["PRVSLY_TEST_API=1", "PRVSLY_VERSION=" + release],
                           check=False)
    if built.returncode != 0:
        raise ReleaseError("make %s failed" % " ".join(boards))
    commit = run(["git", "-C", check_card.ROOT, "rev-parse", "HEAD"]).strip()
    with tempfile.TemporaryDirectory() as folder:
        for kernel in KERNEL_NAMES:
            with open(os.path.join(BUILD_FOLDER, check_card.KERNELS[kernel], kernel), "rb") as source, \
                    open(os.path.join(folder, kernel), "wb") as copy:
                copy.write(source.read())
        sums = os.path.join(folder, SUMS_NAME)
        with open(sums, "w", encoding="ascii", newline="") as file:
            file.write(sums_text(folder, KERNEL_NAMES))
        with open(os.path.join(folder, SIGNATURE_NAME), "wb") as file:
            file.write(sign(sums, private_der))
        problems = folder_problems(folder, kernel_source_key(), PRERELEASE_ASSET_NAMES)
        if problems:
            raise ReleaseError("The staged prerelease fails its own check:\n" + "\n".join(problems))
        address = gh(["release", "create", name, "--prerelease", "--target", commit, "--title", TITLE % release,
                      "--notes-file", notes_file] + [os.path.join(folder, asset) for asset in PRERELEASE_ASSET_NAMES]).strip()
    check_draft(name, PRERELEASE_ASSET_NAMES)
    return address


def delete_prerelease(release):
    """Deletes the test prerelease tag(RELEASE) and its tag. Raises ReleaseError for a RELEASE that is no test
    prerelease's version, and for a release by that tag that is no prerelease."""
    name = tag(prerelease_version(release))
    if gh(["release", "view", name, "--json", "isPrerelease", "--jq", ".isPrerelease"]).strip() != "true":
        raise ReleaseError("%s is no prerelease" % name)
    gh(["release", "delete", name, "--cleanup-tag", "--yes"])
    return name


def publish():
    """Checks the draft of this release from a fresh download and publishes it once its commit is on MAIN_BRANCH.
    Returns its address."""
    name = tag()
    if gh(["release", "view", name, "--json", "isDraft", "--jq", ".isDraft"]).strip() != "true":
        raise ReleaseError("%s is no draft" % name)
    check_draft(name)
    commit = gh(["release", "view", name, "--json", "targetCommitish", "--jq", ".targetCommitish"]).strip()
    run(["git", "-C", check_card.ROOT, "fetch", "--quiet", REMOTE, MAIN_BRANCH])
    on_main = subprocess.run(["git", "-C", check_card.ROOT, "merge-base", "--is-ancestor", commit, "FETCH_HEAD"],
                             capture_output=True, check=False)
    if on_main.returncode != 0:
        raise ReleaseError("%s's commit %s is not on %s/%s" % (name, commit, REMOTE, MAIN_BRANCH))
    return gh(["release", "edit", name, "--draft=false"]).strip()


def main(arguments):
    """Does what ARGUMENTS ask (see the module's docstring) and says what it did."""
    try:
        if arguments == [CREATE_KEY_OPTION]:
            print("The private key is in the login Keychain as %s. kReleaseKey's bytes for %s:"
                  % (KEYCHAIN_SERVICE, os.path.relpath(RELEASE_KEY_SOURCE, check_card.ROOT)))
            print(release_key_lines(create_key()))
        elif arguments == [PUBLISH_OPTION]:
            print("Published: " + publish())
        elif len(arguments) == 4 and arguments[0] == PRERELEASE_OPTION and arguments[2] == NOTES_OPTION:
            print("Prerelease, read back and verified: " + prerelease(arguments[1], arguments[3]))
        elif len(arguments) == 2 and arguments[0] == DELETE_PRERELEASE_OPTION:
            print("Deleted with its tag: " + delete_prerelease(arguments[1]))
        elif len(arguments) == 2 and arguments[0] == NOTES_OPTION:
            print("Draft, read back and verified: " + draft(arguments[1]))
        else:
            print(__doc__.strip(), file=sys.stderr)
            return 2
    except (ReleaseError, card_image.ImageError, card_mirror.MirrorError) as error:
        print(error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
