#!/usr/bin/env python3
"""Tests of secrets_file.py: only the keys asked for are read, nothing in a value is expanded, and a value that is
not one word is refused by its key without the value. ~/.secrets is never read.

    python3 scripts/build/secrets_file_test.py
"""

import unittest

import secrets_file

# Lines of a secrets file of the tests' own, one key set twice.
SECRETS_TEXT = """export SSID=first
export SSID='Test Net'
OTHER=$(date)
WIFI_PW="Pass-word!"
"""


class SecretsFileTest(unittest.TestCase):
    def test_only_the_keys_asked_for_are_read_by_their_last_lines(self):
        self.assertEqual(secrets_file.secret_values(SECRETS_TEXT, {"SSID", "WIFI_PW"}),
                         {"SSID": "Test Net", "WIFI_PW": "Pass-word!"})

    def test_nothing_in_a_value_is_expanded(self):
        self.assertEqual(secrets_file.secret_values('SSID="Net $HOME $(date)"\n', {"SSID"}),
                         {"SSID": "Net $HOME $(date)"})

    def test_a_value_that_is_not_one_word_is_refused_by_its_key_without_the_value(self):
        with self.assertRaises(secrets_file.SecretError) as raised:
            secrets_file.secret_values("SSID=Test Net\n", {"SSID"})
        self.assertIn("SSID", str(raised.exception))
        self.assertNotIn("Net", str(raised.exception))


if __name__ == "__main__":
    unittest.main()
