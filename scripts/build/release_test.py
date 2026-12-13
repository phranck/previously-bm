#!/usr/bin/env python3
"""Tests of release.py: the tag, SHA256SUMS, the signature, kReleaseKey and the images the manifest lists, on files
and keys of the tests' own. Neither the Keychain, GitHub nor the mirror is reached.

    python3 scripts/build/release_test.py
"""

import hashlib
import lzma
import os
import subprocess
import tempfile
import unittest

import card_image
import imager_manifest
import known_systems
import release
import version

# A kernel's content in the tests, by its name.
KERNELS = {"previously-pi4.img": b"kernel for the Pi 4\n", "previously-pi5.img": b"kernel for the Pi 5\n"}
# The unpacked card image of every system in the tests.
UNPACKED_IMAGE = b"card image\n"
# Raspberry Pi's list of boards in the tests: the two the image starts on.
OFFICIAL = {"imager": {"devices": [{"name": "Raspberry Pi 5", "tags": ["pi5-64bit"]},
                                   {"name": "Raspberry Pi 4", "tags": ["pi4-64bit"]}]}}
# The release date in the tests' manifests.
DATE = "2026-12-07"
# The install script's content in the tests.
INSTALL_SCRIPT = b"#!/usr/bin/env bash\n"
# The prefix every DER SubjectPublicKeyInfo of a P-256 key starts with: the algorithm id-ecPublicKey, the curve
# prime256v1 and the bit string's head, before the uncompressed point's 0x04.
P256_KEY_PREFIX = bytes.fromhex("3059301306072a8648ce3d020106082a8648ce3d030107034200")
# The marker of an uncompressed point, which follows P256_KEY_PREFIX.
UNCOMPRESSED_POINT = 0x04
# The length of such a key: `91` bytes, P256_KEY_PREFIX, the marker and two coordinates of 32 bytes
# (`kReleaseKeyBytes` in interface/admin-kernel/release_key.hpp).
P256_KEY_BYTES = 91
# The tag of the stand-in Web Admin's release in PinnedRepository.
PINNED_TAG = "v1.1.0"


class ReleaseFolder(unittest.TestCase):
    """A folder of the test's own holding KERNELS."""

    def setUp(self):
        self.scratch = tempfile.TemporaryDirectory()
        self.folder = os.path.join(self.scratch.name, "release")
        self.images = os.path.join(self.scratch.name, "images")
        os.makedirs(self.folder)
        os.makedirs(self.images)
        for name, content in KERNELS.items():
            self.write(name, content)

    def tearDown(self):
        self.scratch.cleanup()

    def write_image(self):
        """Writes a card image of UNPACKED_IMAGE for every system to the folder of the images, and the manifest that
        lists them and the install script to the release's folder."""
        for system, _ in known_systems.systems():
            with lzma.open(os.path.join(self.images, card_image.image_name(system)), "wb",
                           format=lzma.FORMAT_XZ) as file:
                file.write(UNPACKED_IMAGE)
        self.write(imager_manifest.MANIFEST_NAME,
                   imager_manifest.text(imager_manifest.listing(self.images, OFFICIAL, DATE)).encode())
        self.write(release.INSTALL_SCRIPT_NAME, INSTALL_SCRIPT)

    def write(self, name, content):
        """Writes the bytes CONTENT to NAME in the folder and gives its path."""
        path = os.path.join(self.folder, name)
        with open(path, "wb") as file:
            file.write(content)
        return path


class PinnedRepository:
    """A git repository of the test's own standing in for the Web Admin's: a commit tagged PINNED_TAG, `tagged`,
    and a commit after it, `later`. Used as a context manager, which removes it."""

    def __enter__(self):
        self.scratch = tempfile.TemporaryDirectory()
        self.folder = self.scratch.name
        self.git("init", "--quiet")
        self.tagged = self.commit("version 1.1.0")
        self.git("tag", PINNED_TAG)
        self.later = self.commit("a fix after the tag")
        return self

    def __exit__(self, *exception):
        self.scratch.cleanup()

    def git(self, *arguments):
        """What git ARGUMENTS in the repository writes to its standard output, with an author of the test's own."""
        return subprocess.run(["git", "-C", self.folder, "-c", "user.name=test", "-c", "user.email=test@example.com",
                               "-c", "commit.gpgsign=false", "-c", "tag.gpgsign=false"] + list(arguments),
                              capture_output=True, text=True, check=True).stdout

    def commit(self, message):
        """Makes an empty commit with MESSAGE and gives its full hash."""
        self.git("commit", "--quiet", "--allow-empty", "--message", message)
        return self.git("rev-parse", "HEAD").strip()


class TagTest(unittest.TestCase):
    def test_the_tag_is_the_release_after_a_v(self):
        self.assertEqual(release.tag(), "v" + version.RELEASE)
        self.assertRegex(release.tag(), r"^v(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$")

    def test_a_release_carries_both_kernels_their_sums_the_manifest_and_the_install_script_and_no_image(self):
        self.assertEqual(release.ASSET_NAMES,
                         ["SHA256SUMS", "SHA256SUMS.sig", "install.sh", "previously-bm.rpi-imager-manifest",
                          "previously-pi4.img", "previously-pi5.img"])

    def test_the_mirror_holds_a_card_image_per_system(self):
        self.assertEqual(sorted(release.IMAGE_NAMES),
                         ["previously-bm-nextstep-2.2.img.xz", "previously-bm-nextstep-3.0.img.xz",
                          "previously-bm-nextstep-3.2.img.xz", "previously-bm-nextstep-3.3.img.xz",
                          "previously-bm-openstep-4.0.img.xz", "previously-bm-openstep-4.2.img.xz"])

    def test_the_install_script_is_in_the_repository(self):
        self.assertTrue(os.path.isfile(release.INSTALL_SCRIPT))


class PrereleaseTest(unittest.TestCase):
    def test_a_prerelease_carries_the_kernels_and_their_signed_sums_alone(self):
        self.assertEqual(release.PRERELEASE_ASSET_NAMES, ["SHA256SUMS", "SHA256SUMS.sig", "previously-pi4.img", "previously-pi5.img"])

    def test_a_prerelease_version_has_a_suffix(self):
        for text in ["0.2.1-test", "1.0.0-rc.1", "10.20.30-a-b"]:
            self.assertEqual(release.prerelease_version(text), text)
            self.assertEqual(release.tag(text), "v" + text)

    def test_a_release_number_and_other_texts_are_no_prerelease_version(self):
        for text in [version.RELEASE, "0.2.1", "v0.2.1-test", "0.2.1-", "0.2.1-te st", "01.2.3-test", "0.2-test",
                     "0.2.1-" + "a" * 33, ""]:
            with self.assertRaises(release.ReleaseError):
                release.prerelease_version(text)


class SumsTest(ReleaseFolder):
    def test_each_kernel_has_a_line_as_sha256sum_writes_it(self):
        text = release.sums_text(self.folder, release.KERNEL_NAMES)
        lines = text.splitlines()
        self.assertEqual(len(lines), len(release.KERNEL_NAMES))
        for line, name in zip(lines, release.KERNEL_NAMES):
            digest = hashlib.sha256(KERNELS[name]).hexdigest()
            self.assertEqual(line, "%s  %s" % (digest, name))
        self.assertTrue(text.endswith("\n"))

    def test_the_sums_read_back_as_written(self):
        text = release.sums_text(self.folder, release.KERNEL_NAMES)
        self.assertEqual(sorted(release.read_sums(text)), release.KERNEL_NAMES)
        self.assertEqual(release.sums_problems(self.folder, text, release.KERNEL_NAMES), [])

    def test_a_changed_kernel_is_found(self):
        text = release.sums_text(self.folder, release.KERNEL_NAMES)
        self.write("previously-pi5.img", b"another kernel\n")
        self.assertEqual(release.sums_problems(self.folder, text, release.KERNEL_NAMES),
                         ["previously-pi5.img is not the file SHA256SUMS lists"])

    def test_a_kernel_left_out_is_found(self):
        text = release.sums_text(self.folder, ["previously-pi4.img"])
        self.assertEqual(release.sums_problems(self.folder, text, release.KERNEL_NAMES),
                         ["SHA256SUMS does not list previously-pi5.img"])

    def test_a_file_the_release_does_not_carry_is_found(self):
        self.write("nextagent", b"agent\n")
        text = release.sums_text(self.folder, release.KERNEL_NAMES + ["nextagent"])
        self.assertEqual(release.sums_problems(self.folder, text, release.KERNEL_NAMES),
                         ["SHA256SUMS lists nextagent, which a release does not carry"])

    def test_a_line_that_is_no_digest_is_refused(self):
        problems = release.sums_problems(self.folder, "not a digest\n", release.KERNEL_NAMES)
        self.assertEqual(len(problems), 1)
        self.assertIn("not a digest and a name", problems[0])

    def test_a_name_listed_twice_is_refused(self):
        line = release.sums_text(self.folder, ["previously-pi4.img"])
        with self.assertRaises(release.ReleaseError):
            release.read_sums(line + line)


class SignatureTest(ReleaseFolder):
    def setUp(self):
        super().setUp()
        self.private_der = release.new_private_key()
        self.public_der = release.public_key_of(self.private_der)
        self.write(release.SUMS_NAME, release.sums_text(self.folder, release.KERNEL_NAMES).encode())
        self.sums = os.path.join(self.folder, release.SUMS_NAME)
        self.signature = self.write(release.SIGNATURE_NAME, release.sign(self.sums, self.private_der))
        self.write_image()

    def test_the_key_is_a_named_p256_key(self):
        self.assertEqual(len(self.public_der), P256_KEY_BYTES)
        self.assertTrue(self.public_der.startswith(P256_KEY_PREFIX))
        self.assertEqual(self.public_der[len(P256_KEY_PREFIX)], UNCOMPRESSED_POINT)

    def test_the_signature_verifies(self):
        self.assertTrue(release.verifies(self.sums, self.signature, self.public_der))
        self.assertEqual(release.folder_problems(self.folder, self.public_der, images=self.images), [])

    def test_a_changed_sums_fails_the_signature(self):
        with open(self.sums, "a", encoding="ascii") as file:
            file.write(release.SUMS_LINE % ("0" * 64, "previously-pi4.img"))
        self.assertFalse(release.verifies(self.sums, self.signature, self.public_der))

    def test_a_sums_listing_another_kernel_fails_the_signature(self):
        self.write("previously-pi4.img", b"another kernel\n")
        self.write(release.SUMS_NAME, release.sums_text(self.folder, release.KERNEL_NAMES).encode())
        self.assertFalse(release.verifies(self.sums, self.signature, self.public_der))
        self.assertIn("SHA256SUMS.sig is no signature of SHA256SUMS by kReleaseKey (interface/admin-kernel/release_key.hpp)",
                      release.folder_problems(self.folder, self.public_der, images=self.images))

    def test_another_key_fails_the_signature(self):
        other = release.public_key_of(release.new_private_key())
        self.assertFalse(release.verifies(self.sums, self.signature, other))

    def test_a_manifest_that_does_not_name_the_image_is_found(self):
        with lzma.open(os.path.join(self.images, card_image.image_name("nextstep-3.3")), "wb",
                       format=lzma.FORMAT_XZ) as file:
            file.write(b"another card image\n")
        problems = release.folder_problems(self.folder, self.public_der, images=self.images)
        self.assertTrue(problems)
        self.assertTrue(all(line.startswith(imager_manifest.MANIFEST_NAME) for line in problems))

    def test_an_image_missing_from_the_mirror_is_found(self):
        os.remove(os.path.join(self.images, card_image.image_name("openstep-4.0")))
        self.assertEqual(len(release.folder_problems(self.folder, self.public_der, images=self.images)), 1)
        self.assertEqual(len(release.folder_problems(self.folder, self.public_der)), 1)

    def test_a_prerelease_folder_is_checked_without_a_manifest(self):
        for name in release.ASSET_NAMES:
            if name not in release.PRERELEASE_ASSET_NAMES:
                os.remove(os.path.join(self.folder, name))
        self.assertEqual(release.folder_problems(self.folder, self.public_der, release.PRERELEASE_ASSET_NAMES), [])
        self.assertEqual(len(release.folder_problems(self.folder, self.public_der, images=self.images)), 1)

    def test_a_file_more_or_less_is_refused(self):
        self.write("nextagent", b"agent\n")
        self.assertEqual(len(release.folder_problems(self.folder, self.public_der, images=self.images)), 1)
        os.remove(os.path.join(self.folder, "nextagent"))
        os.remove(self.signature)
        self.assertEqual(len(release.folder_problems(self.folder, self.public_der, images=self.images)), 1)


class PartsTest(unittest.TestCase):
    def test_version_py_gives_both_releases(self):
        text = 'PRODUCT = "Previously BM"\nRELEASE = "0.2.1"\nCOCKPIT_RELEASE = "1.0.0"\n'
        self.assertEqual(release.version_numbers(text), ("0.2.1", "1.0.0"))

    def test_an_older_version_py_has_no_cockpit_release(self):
        self.assertEqual(release.version_numbers('RELEASE = "0.2.0"\n'), ("0.2.0", None))

    def test_version_js_gives_the_interfaces_release(self):
        self.assertEqual(release.interface_number('export const INTERFACE_VERSION = "1.1.0";\n'), "1.1.0")
        self.assertIsNone(release.interface_number(None))

    def test_this_checkout_names_its_parts_as_version_py_does(self):
        names = [name for name, _ in release.parts("HEAD")]
        numbers = dict(release.parts("HEAD"))
        self.assertEqual(names, [version.PRODUCT, release.COCKPIT_PART, release.WEB_ADMIN_PART])
        self.assertEqual(numbers[version.PRODUCT], version.RELEASE)
        self.assertEqual(numbers[release.COCKPIT_PART], version.COCKPIT_RELEASE)

    def test_the_previous_release_is_the_highest_release_tag_below_this_one(self):
        tags = ["v0.1.3", "v0.2.0", "v0.2.1-test", "v0.10.0", "v0.2.1", "other"]
        self.assertEqual(release.previous_release(tags, "0.2.1"), "v0.2.0")
        self.assertEqual(release.previous_release(tags, "0.11.0"), "v0.10.0")
        self.assertIsNone(release.previous_release(tags, "0.1.3"))

    def test_the_table_marks_each_part_changed_since_the_previous_release(self):
        now = [("Previously BM", "0.2.1"), ("Cockpit", "1.0.0"), ("Web Admin", "1.1.0")]
        before = [("Previously BM", "0.2.0"), ("Cockpit", None), ("Web Admin", "1.1.0")]
        self.assertEqual(release.parts_table(now, before, "v0.2.0"),
                         "| Part | Version | Since v0.2.0 |\n"
                         "| --- | --- | --- |\n"
                         "| Previously BM | 0.2.1 | changed |\n"
                         "| Cockpit | 1.0.0 | new |\n"
                         "| Web Admin | 1.1.0 | unchanged |\n")

    def test_a_first_release_lists_its_parts_alone(self):
        now = [("Previously BM", "0.2.1"), ("Cockpit", "1.0.0"), ("Web Admin", "1.1.0")]
        self.assertEqual(release.parts_table(now, None, None),
                         "| Part | Version |\n"
                         "| --- | --- |\n"
                         "| Previously BM | 0.2.1 |\n"
                         "| Cockpit | 1.0.0 |\n"
                         "| Web Admin | 1.1.0 |\n")

    def test_a_web_admin_pinned_on_its_numbers_tag_passes(self):
        with PinnedRepository() as repository:
            self.assertIsNone(release.pin_problem(repository.folder, repository.tagged, "1.1.0"))

    def test_a_web_admin_pinned_past_its_numbers_tag_is_refused(self):
        with PinnedRepository() as repository:
            problem = release.pin_problem(repository.folder, repository.later, "1.1.0")
        self.assertIn("is not its tag v1.1.0", problem)

    def test_a_web_admin_whose_number_has_no_tag_is_refused(self):
        with PinnedRepository() as repository:
            problem = release.pin_problem(repository.folder, repository.tagged, "1.2.0")
        self.assertIn("has no tag v1.2.0", problem)

    def test_the_notes_end_with_the_table(self):
        self.assertEqual(release.notes_with_parts("What is new.\n", "| table |\n"), "What is new.\n\n| table |\n")


class ReleaseKeyTest(unittest.TestCase):
    def test_the_kernels_key_is_a_named_p256_key(self):
        key = release.kernel_source_key()
        self.assertEqual(len(key), P256_KEY_BYTES)
        self.assertTrue(key.startswith(P256_KEY_PREFIX))
        self.assertEqual(key[len(P256_KEY_PREFIX)], UNCOMPRESSED_POINT)

    def test_printed_bytes_read_back_from_a_header(self):
        key = release.public_key_of(release.new_private_key())
        header = "inline constexpr std::array<std::uint8_t, 91> kReleaseKey{\n%s\n};\n" % release.release_key_lines(key)
        self.assertEqual(release.release_key(header), key)

    def test_a_header_without_the_key_is_refused(self):
        with self.assertRaises(release.ReleaseError):
            release.release_key("inline constexpr int kOther{1};\n")


if __name__ == "__main__":
    unittest.main()
