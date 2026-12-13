#!/usr/bin/env python3
"""Tests of card_mirror.py: the images' addresses and folders on the mirror, the account read from a secrets file of
the tests' own, the upload's commands and the release folders a prune takes away. Neither ~/.secrets nor the mirror
is reached.

    python3 scripts/build/card_mirror_test.py
"""

import os
import tempfile
import unittest

import card_mirror

# A secrets file of the tests' own: the mirror's account between lines of other keys.
SECRETS_TEXT = '''export SSID=net
export W4Y_PRVSLY_FTP_URL=sftp://sftp.example
W4Y_PRVSLY_FTP_USER="cards"
export W4Y_PRVSLY_FTP_PASSWORD='pass word$'
'''


class MirrorTest(unittest.TestCase):
    def test_an_image_is_served_in_its_releases_folder_of_the_bare_metal_cards(self):
        self.assertEqual(card_mirror.image_address("0.3.0", "previously-bm-nextstep-3.3.img.xz"),
                         "https://previous.li/nextfiles/cards/bm/v0.3.0/previously-bm-nextstep-3.3.img.xz")
        self.assertEqual(card_mirror.remote_folder("0.3.0"), "website/nextfiles/cards/bm/v0.3.0")

    def write_secrets(self, text):
        """The path of a secrets file holding TEXT, removed after the test."""
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        path = os.path.join(folder.name, "secrets")
        with open(path, "w", encoding="utf-8") as file:
            file.write(text)
        return path

    def test_the_account_is_read_from_the_secrets_file(self):
        self.assertEqual(card_mirror.account(self.write_secrets(SECRETS_TEXT)),
                         ("sftp://sftp.example", "cards", "pass word$"))

    def test_a_missing_key_is_refused_without_showing_a_value(self):
        path = self.write_secrets(SECRETS_TEXT.replace("W4Y_PRVSLY_FTP_USER", "OTHER_USER"))
        with self.assertRaises(card_mirror.MirrorError) as refused:
            card_mirror.account(path)
        self.assertIn("W4Y_PRVSLY_FTP_USER", str(refused.exception))
        self.assertNotIn("pass word", str(refused.exception))

    def test_the_upload_makes_the_releases_folder_and_puts_each_image_there(self):
        self.assertEqual(card_mirror.upload_commands("/staged", ["a.img.xz", "b.img.xz"], "0.3.0"),
                         ["mkdir -p -f website/nextfiles/cards/bm/v0.3.0;",
                          "put -O website/nextfiles/cards/bm/v0.3.0 /staged/a.img.xz;",
                          "put -O website/nextfiles/cards/bm/v0.3.0 /staged/b.img.xz;"])

    def test_a_prune_keeps_the_releases_named_and_anything_that_is_no_release_folder(self):
        listing = "v0.2.1/\nv0.2.2/\nv0.3.0/\nREADME.txt\nv0.3.0-test/\n"
        self.assertEqual(card_mirror.to_prune(listing, {"0.2.2", "0.3.0"}), ["v0.2.1"])
        self.assertEqual(card_mirror.to_prune(listing, {None, "0.3.0"}), ["v0.2.1", "v0.2.2"])


if __name__ == "__main__":
    unittest.main()
