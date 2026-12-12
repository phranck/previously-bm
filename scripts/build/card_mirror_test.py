#!/usr/bin/env python3
"""Tests of card_mirror.py: the images' addresses and folders on the mirror, the account read from what the Keychain
prints, the upload's commands and the release folders a prune takes away. Neither the Keychain nor the mirror is
reached.

    python3 scripts/build/card_mirror_test.py
"""

import unittest

import card_mirror

# What `security find-internet-password` prints for the mirror's account in the tests, with a port.
KEYCHAIN_TEXT = '''keychain: "/Users/someone/Library/Keychains/login.keychain-db"
version: 512
class: "inet"
attributes:
    "acct"<blob>="cards"
    "port"<uint32>=2222
    "ptcl"<uint32>="sftp"
    "srvr"<blob>="sftp.example"
'''


class MirrorTest(unittest.TestCase):
    def test_an_image_is_served_in_its_releases_folder_of_the_bare_metal_cards(self):
        self.assertEqual(card_mirror.image_address("0.3.0", "previously-bm-nextstep-3.3.img.xz"),
                         "https://previous.li/nextfiles/cards/bm/v0.3.0/previously-bm-nextstep-3.3.img.xz")
        self.assertEqual(card_mirror.remote_folder("0.3.0"), "website/nextfiles/cards/bm/v0.3.0")

    def test_the_account_is_read_from_the_keychains_attributes(self):
        self.assertEqual(card_mirror.keychain_account(KEYCHAIN_TEXT), ("sftp://sftp.example:2222", "cards"))
        without_port = KEYCHAIN_TEXT.replace('"port"<uint32>=2222', '"port"<uint32>=0')
        self.assertEqual(card_mirror.keychain_account(without_port), ("sftp://sftp.example", "cards"))

    def test_an_item_without_a_server_is_refused(self):
        with self.assertRaises(card_mirror.MirrorError):
            card_mirror.keychain_account(KEYCHAIN_TEXT.replace('"srvr"<blob>="sftp.example"', '"srvr"<blob>=<NULL>'))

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
