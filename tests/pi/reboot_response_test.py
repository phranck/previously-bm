#!/usr/bin/env python3
"""Tests of reboot_response.accepted_reboot()."""

import unittest

import reboot_response


class AcceptedRebootTest(unittest.TestCase):
    def test_the_successful_immediate_reboot_answer(self):
        body = (b'{"ok":true,"reason":"board.on-its-way",'
                b'"action":"reboot","running":true}')
        self.assertTrue(reboot_response.accepted_reboot(body))

    def test_another_action_reason_or_state_is_not_accepted(self):
        for body in (
            b'{"ok":false,"reason":"board.on-its-way","action":"reboot","running":true}',
            b'{"ok":true,"reason":"guest.still-shutting-down","action":"reboot","running":true}',
            b'{"ok":true,"reason":"board.on-its-way","action":"poweroff","running":true}',
            b'{"ok":true,"reason":"board.on-its-way","action":"reboot","running":false}',
            b'not json',
        ):
            with self.subTest(body=body):
                self.assertFalse(reboot_response.accepted_reboot(body))


if __name__ == "__main__":
    unittest.main()
