"""Offline acceptance checks. No sockets, credentials or physical media."""

import os
import sys
import unittest
from unittest.mock import patch

sys.dont_write_bytecode = True
import cockpit_previews as client  # noqa: E402


class Fixture:
    def __init__(self):
        self.commands = []
        self.kernel = {"test_build": False, "model": "Raspberry Pi CM4", "commit": "abcdef123", "boot": "same"}
        self.storage = {"state": "available", "capacity_mib": 29824, "boot_mib": 3584, "free_mib": 26240,
                        "confirmed": False, "target_mask": 0}
        self.mode = "images"
        self.focus = "cancel"
        self.changed = False
        self.local = False

    def request(self, path, body=None):
        if path == "/utcp":
            return {"tools": [{"name": name, "tool_call_template": {
                "http_method": "POST" if route == client.ACTION else "GET",
                "url": "${PRVSLY_ADMIN_ORIGIN}" + route, "headers": {"Origin": "${PRVSLY_ADMIN_ORIGIN}"},
                "body_field": "body", "auth": {"var_name": "previously_session"}}}
                for name, route in client.TOOLS.items()]}
        if path == client.SYSTEM:
            return {"kernel": self.kernel, "menu": False, "drives": []}
        if path == client.ACTION:
            if body["revision"] != len(self.commands) + 1:
                raise AssertionError("incorrect revision")
            self.commands.append(body["action"])
            if body["action"] in client.MODES:
                self.mode = body["action"]
            return {"ok": True}
        if path != client.STATE:
            raise AssertionError("unexpected path")
        command = self.commands[-1] if self.commands else None
        opened = command not in (None, "close")
        asking = command == "preview"
        used, mask = {"images": (26240, 0), "single": (2048, 2), "multiple": (8189, 30)}[self.mode]
        storage = self.storage.copy()
        if self.changed and command == "cancel":
            storage["confirmed"] = True
        return {"revision": len(self.commands) + 1, "applied": len(self.commands), "open": opened,
                "remote": opened and not self.local, "pending": False, "storage": storage,
                "panel": "eMMC-Memory", "focus": self.focus, "dialog": "emmc" if asking else "",
                "actions": ["cancel"] if asking else ["open", "emmc", "cancel", "preview", "close", *client.MODES],
                "preview": {"mode": self.mode, "available": True, "used_mib": used, "remaining_mib": 26240 - used,
                            "target_mask": mask, "disk_mib": 2047 if mask else 0}}


class Acceptance(unittest.TestCase):
    def test_three_cancellations(self):
        fixture = Fixture()
        result = client.verify(fixture.request, "abcdef123")
        self.assertEqual(list(result["previews_cancelled"]), list(client.MODES))
        self.assertEqual(fixture.commands, ["open", "emmc", "images", "preview", "cancel", "single", "preview",
                                            "cancel", "multiple", "preview", "cancel", "cancel", "close"])

    def test_refuse_wrong_build_and_layout_before_opening(self):
        for field in ("test_build", "commit", "model", "confirmed", "state"):
            fixture = Fixture()
            target = fixture.kernel if field in fixture.kernel else fixture.storage
            target[field] = True
            with self.assertRaises(client.Refused):
                client.verify(fixture.request, "abcdef123")
            self.assertFalse(fixture.commands)

    def test_stop_on_interference_or_changed_confirmation(self):
        for field, value, last in (("local", True, "open"), ("focus", "confirm", "preview"),
                                   ("changed", True, "cancel")):
            fixture = Fixture()
            setattr(fixture, field, value)
            with self.assertRaises(client.Refused):
                client.verify(fixture.request, "abcdef123")
            self.assertEqual(fixture.commands[-1], last)

    def test_no_lease_no_network(self):
        with patch.dict(os.environ, {}, clear=True), patch("http.client.HTTPConnection") as connection:
            with self.assertRaises(client.Refused):
                client.transport("nextcm4.local", client.STATE)
            connection.assert_not_called()


if __name__ == "__main__":
    unittest.main()
