"""The OS list Raspberry Pi Imager reads the image from, held against what the
Imager asks of an entry and against the release that carries it.

Nothing here reaches the network: the image is a few bytes compressed the way
the real one is, and Raspberry Pi's own list is one written down here.
"""

import copy
import hashlib
import importlib.util
import json
import lzma
import pathlib
import re

import pytest

#: Where the image's own files live, beside the admin rather than inside it.
IMAGE = pathlib.Path(__file__).resolve().parent.parent.parent / "image"


@pytest.fixture(scope="module")
def os_list():
    """`image/os_list.py`, imported by path, as `build` is in test_packaging."""
    spec = importlib.util.spec_from_file_location("os_list", IMAGE / "os_list.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


#: What Raspberry Pi's own list says about the two boards and one more, as the
#: Imager reads them from its `imager.devices`.
OFFICIAL = {"imager": {"devices": [
    {"name": "Raspberry Pi 5", "tags": ["pi5-64bit", "pi5-32bit"]},
    {"name": "Raspberry Pi 4", "tags": ["pi4-64bit", "pi4-32bit"]},
    {"name": "Raspberry Pi 3", "tags": ["pi3-64bit", "pi3-32bit"]},
]}}


@pytest.fixture
def image(tmp_path):
    """A disk image of a few bytes, compressed with xz as the build does it.

    @returns (pathlib.Path, bytes): the compressed file and what it holds.
    """
    held = b"a disk image" * 1000
    path = tmp_path / "previously-raspberry-pi.img.xz"
    path.write_bytes(lzma.compress(held))
    return path, held


@pytest.fixture
def entries(os_list, image):
    """@returns list of dict, the entries the list carries for that image."""
    return os_list.listing(image[0], OFFICIAL, "2026-10-25")["os_list"]


def test_there_is_one_entry_for_each_board_with_its_own_picture(os_list, entries):
    """The Imager shows only the entries whose devices carry a tag of the board
    chosen a step before (rpi-imager os-list-schema.json), so each board gets
    an entry of its own and sees its own drawing beside it."""
    from previously import server

    assert [entry["devices"] for entry in entries] == [["pi5-64bit"], ["pi4-64bit"]]
    assert [entry["icon"] for entry in entries] == [
        os_list.RELEASE_ASSET % (server.RELEASE, "previously-%s.png" % board)
        for board in ("pi5", "pi4")]


def test_both_entries_write_the_same_image(entries):
    assert len({(entry["url"], entry["extract_sha256"]) for entry in entries}) == 1


def test_an_entry_says_what_the_imager_checks_the_image_against(image, entries):
    """The Imager checks what it wrote against the size and the digest of the
    image as it is unpacked, not as it was downloaded (rpi-imager
    doc/schema-notes.md)."""
    path, held = image

    for entry in entries:
        assert entry["extract_size"] == len(held)
        assert entry["extract_sha256"] == hashlib.sha256(held).hexdigest()
        assert entry["image_download_size"] == path.stat().st_size
        assert entry["release_date"] == "2026-10-25"


def test_an_entry_has_every_field_the_imager_requires(entries):
    """The fields rpi-imager's schema notes list as required for an entry, and
    the customisation Raspberry Pi OS trixie itself is given, which is how the
    Imager sets the user, the hostname and the Wi-Fi."""
    for entry in entries:
        for field in ("name", "description", "icon", "url", "extract_size",
                      "extract_sha256", "image_download_size", "release_date",
                      "devices"):
            assert entry[field], field
        assert entry["init_format"] == "cloudinit-rpi"


def test_the_entry_points_at_the_image_of_its_own_release(os_list, entries):
    """At the release that carries this list rather than at the newest one, so
    the digest in a list always belongs to the image it names."""
    from previously import server

    for entry in entries:
        assert entry["url"] == ("https://github.com/phranck/previously/releases/download/"
                                "v%s/%s" % (server.RELEASE, os_list.ASSET))


def test_the_list_carries_the_boards_the_image_is_for_and_no_others(os_list, image):
    """Taken from Raspberry Pi's own list by their tags, so the Imager shows
    them as it shows them for Raspberry Pi OS."""
    devices = os_list.listing(image[0], OFFICIAL, "2026-10-25")["imager"]["devices"]

    assert [device["name"] for device in devices] == ["Raspberry Pi 5", "Raspberry Pi 4"]


def test_a_picture_is_the_admins_own_drawing_of_its_board(os_list):
    """Every board the list names has its drawing in the admin, which is where
    the picture is made from rather than a second copy of it."""
    for board in os_list.BOARDS.values():
        assert (os_list.PARTS / ("board-%s.svg" % board)).is_file(), board


def test_a_picture_is_square_and_keeps_the_drawing_whole(os_list):
    """The drawing is wider than it is high, and the Imager's own pictures are
    square. Only the size changes, so the drawing keeps its proportions and
    stands in the middle, as SVG places a viewBox in a box of another shape."""
    drawing = (os_list.PARTS / "board-pi5.svg").read_text(encoding="utf-8")
    root = re.search(r"<svg[^>]*>", os_list.squared(drawing)).group(0)

    assert 'width="%d"' % os_list.ICON_SIDE in root
    assert 'height="%d"' % os_list.ICON_SIDE in root
    assert re.search(r'viewBox="0 0 72 48"', root)
    assert os_list.squared(drawing).replace(root, "") == drawing.replace(
        re.search(r"<svg[^>]*>", drawing).group(0), "")


def test_the_list_is_a_file_the_imager_opens_with_a_double_click(os_list):
    """Raspberry Pi Imager opens a file of the type .rpi-imager-manifest with a
    double click (rpi-imager src/main.cpp), and `os_list.LIST` is the one place
    that name is written."""
    assert os_list.LIST.endswith(".rpi-imager-manifest")


#: The release date the command is given.
RELEASE_DATE = "2026-10-25"


def devices_file(tmp_path, official=None):
    """Writes a device list as a reviewed copy would be.

    @param tmp_path - Where it goes.
    @param official - dict, the list; OFFICIAL where None.
    @returns (pathlib.Path, str): the file and its SHA-256.
    """
    data = json.dumps(OFFICIAL if official is None else official).encode("utf-8")
    path = tmp_path / "os_list_imagingutility_v4.json"
    path.write_bytes(data)
    return path, hashlib.sha256(data).hexdigest()


@pytest.fixture
def command(os_list, image, monkeypatch):
    """Runs the command line on the test's image, with the pictures written as
    empty files, since what they show is not what these tests are about.

    @returns function of (into, devices, sha256, date=RELEASE_DATE) to the
      command's exit status.
    """
    monkeypatch.setattr(os_list, "rendered", lambda drawing, into: into.write_bytes(b""))

    def run(into, devices, sha256, date=RELEASE_DATE):
        return os_list.main([str(image[0]), "--into", str(into), "--release-date", date,
                             "--devices", str(devices), "--devices-sha256", sha256])
    return run


def test_two_runs_from_the_same_inputs_write_the_same_list(os_list, image, command, tmp_path):
    """One image, one device list and one date give one list, byte for byte,
    whatever day it is written on, and it is what listing() says."""
    devices, sha256 = devices_file(tmp_path)

    assert command(tmp_path / "first", devices, sha256) == 0
    assert command(tmp_path / "second", devices, sha256) == 0
    first = (tmp_path / "first" / os_list.LIST).read_bytes()

    assert first == (tmp_path / "second" / os_list.LIST).read_bytes()
    assert json.loads(first) == os_list.listing(image[0], OFFICIAL, RELEASE_DATE)
    assert all(entry["release_date"] == RELEASE_DATE for entry in json.loads(first)["os_list"])


def test_a_list_whose_bytes_changed_is_refused_and_nothing_is_written(command, tmp_path):
    devices, _ = devices_file(tmp_path)
    reviewed = hashlib.sha256(b"the list as reviewed").hexdigest()

    assert command(tmp_path / "into", devices, reviewed) == 1
    assert not (tmp_path / "into").exists()


def without(device_name):
    """OFFICIAL without the device named DEVICE_NAME."""
    official = copy.deepcopy(OFFICIAL)
    official["imager"]["devices"] = [device for device in official["imager"]["devices"]
                                     if device["name"] != device_name]
    return official


def with_device(device):
    """OFFICIAL with DEVICE added at its end."""
    official = copy.deepcopy(OFFICIAL)
    official["imager"]["devices"].append(device)
    return official


@pytest.mark.parametrize("official", [
    without("Raspberry Pi 4"),
    without("Raspberry Pi 5"),
    with_device({"name": "Raspberry Pi 400", "tags": ["pi4-64bit"]}),
    with_device({"name": "Both", "tags": ["pi4-64bit", "pi5-64bit"]}),
], ids=["no-pi4", "no-pi5", "pi4-twice", "one-device-for-both"])
def test_a_list_without_exactly_one_device_for_each_board_is_refused(os_list, image, command,
                                                                     tmp_path, official):
    with pytest.raises(os_list.ListError):
        os_list.listing(image[0], official, RELEASE_DATE)
    devices, sha256 = devices_file(tmp_path, official)
    assert command(tmp_path / "into", devices, sha256) == 1


@pytest.mark.parametrize("record", [
    "Raspberry Pi 2",
    {"tags": ["pi2-32bit"]},
    {"name": "", "tags": []},
    {"name": "Raspberry Pi 2", "tags": "pi2-32bit"},
    {"name": "Raspberry Pi 2", "tags": [2]},
], ids=["text", "no-name", "empty-name", "tags-text", "tag-number"])
def test_a_malformed_device_record_is_refused(os_list, image, record):
    with pytest.raises(os_list.ListError):
        os_list.listing(image[0], with_device(record), RELEASE_DATE)


@pytest.mark.parametrize("official", [{}, {"imager": []}, {"imager": {"devices": {}}}, []],
                         ids=["empty", "imager-list", "devices-object", "list"])
def test_a_list_without_devices_is_refused(os_list, image, official):
    with pytest.raises(os_list.ListError):
        os_list.listing(image[0], official, RELEASE_DATE)


@pytest.mark.parametrize("date", ["2026-13-01", "20261025", "2026-1-5", "yesterday"])
def test_a_date_not_written_yyyy_mm_dd_is_refused(command, tmp_path, date):
    devices, sha256 = devices_file(tmp_path)

    with pytest.raises(SystemExit):
        command(tmp_path / "into", devices, sha256, date)


@pytest.mark.parametrize("sha256", ["", "ABC", "A" * 64, "0" * 63])
def test_a_digest_that_is_no_sha256_is_refused(command, tmp_path, sha256):
    devices, _ = devices_file(tmp_path)

    with pytest.raises(SystemExit):
        command(tmp_path / "into", devices, sha256)


def test_the_command_needs_a_device_list(os_list, image, tmp_path):
    with pytest.raises(SystemExit):
        os_list.main([str(image[0]), "--into", str(tmp_path), "--release-date", RELEASE_DATE,
                      "--devices-sha256", "0" * 64])


def test_a_list_answered_from_anywhere_but_raspberry_pis_host_is_refused(os_list, tmp_path):
    """Checked on the address the answer came from once every redirect is
    followed, before its bytes are read."""
    devices, _ = devices_file(tmp_path)

    with pytest.raises(os_list.ListError):
        os_list.fetched_devices(devices.as_uri())
