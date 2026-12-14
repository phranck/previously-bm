"""Simulate inactive-slot writes on new private FAT images only."""

import os
import shutil
import subprocess
import struct
import unittest

import boot_trial as trial
import card_image as image


class BootTrialTest(unittest.TestCase):
    def create(self, active="A"):
        medium = trial.Trial(active)
        self.addCleanup(shutil.rmtree, medium.folder)
        self.addCleanup(medium.close)
        return medium

    def test_both_directions_keep_selector_active_slot_and_data(self):
        for active, default, candidate in (("A", 2, 3), ("B", 3, 2)):
            with self.subTest(active=active):
                medium = self.create(active)
                medium.disk.seek(0)
                table = medium.disk.read(trial.SECTOR)
                end = image.PARTITION_START_SECTOR
                for index in range(4):
                    entry = image.PARTITION_ENTRY.unpack_from(table, 446 + index * 16)
                    self.assertEqual(entry[2:], (0x0C, b"\xff" * 3, end, trial.SECTORS))
                    end += entry[-1]
                self.assertEqual(end * trial.SECTOR, trial.LENGTH)
                expected = f"[all]\ntryboot_a_b=1\nboot_partition={default}\n[tryboot]\nboot_partition={candidate}\n"
                self.assertEqual(medium.files["selector"], {"autoboot.txt": expected.encode()})
                self.assertEqual(trial.START[medium.inactive], trial.FIRST + (candidate - 1) * trial.SECTORS)
                self.assertNotEqual(medium.expected, medium.hashes[medium.inactive])
                medium.stage()
                binary = os.environ.get("PRVSLY_TRIAL_TEST", "build/host/tests/circle/fatfs_card_partition_test")
                identity = os.fstat(medium.disk.fileno())
                with open(medium.disk.name, "rb") as source:
                    subprocess.run([binary, "--trial", str(identity.st_dev), str(identity.st_ino), str(default)],
                                   stdin=source, check=True)
                medium.verify(staged=True)
                with self.assertRaisesRegex(trial.InvalidTrial, "Incomplete"):
                    medium.verify(staged=False)

    def test_reject_foreign_layout_and_corruption_before_first_write(self):
        medium = self.create()
        base = trial.START["B"] * trial.SECTOR
        # A missing fourth entry, an overlap with A and a partition extending beyond the file.
        for offset, bad in [(510, b"\0\0"), (494, bytes(16)), (486, struct.pack("<I", trial.START["A"])),
                            (506, b"\xff" * 4)] + [(trial.START[role] * trial.SECTOR, b"\0") for role in ("selector", "A", "data")]:
            with self.subTest(offset=offset):
                medium.disk.seek(offset)
                old = medium.disk.read(len(bad))
                self.assertNotEqual(old, bad)
                medium.disk.seek(offset)
                medium.disk.write(bad)
                with self.assertRaises(trial.InvalidTrial):
                    medium.stage()
                self.assertEqual(trial.digest(medium.disk, base, trial.SIZE), medium.hashes["B"])
                medium.disk.seek(offset)
                medium.disk.write(old)
        medium.active, medium.inactive = "B", "A"
        with self.assertRaisesRegex(trial.InvalidTrial, "slot pair"):
            medium.stage()
        medium.active, medium.inactive = "A", "B"
        medium.candidate.seek(0)
        medium.candidate.write(b"\0")
        with self.assertRaisesRegex(trial.InvalidTrial, "candidate"):
            medium.stage()
        medium.candidate.truncate(trial.SIZE - 1)
        with self.assertRaisesRegex(trial.InvalidTrial, "candidate"):
            medium.stage()
        medium.verify(staged=False)

    def test_interrupted_transfer_and_fresh_attempt(self):
        medium = self.create("B")
        medium.candidate.seek(0)
        boot = medium.candidate.read(trial.SECTOR)
        reserved = struct.unpack_from("<H", boot, 14)[0]
        fat = struct.unpack_from("<I", boot, 36)[0]
        data = (reserved + 2 * fat) * trial.SECTOR
        # Increasing prefixes of the same volume, ending inside metadata, both FATs and payload.
        for stop in (0, 2 * trial.SECTOR, reserved * trial.SECTOR + 37, (reserved + fat) * trial.SECTOR + 53,
                     data + 113, data + trial.CHUNK * 3 + 17):
            with self.subTest(stop=stop):
                with self.assertRaises(InterruptedError) as cut:
                    medium.stage(stop)
                self.assertEqual(cut.exception.args, (stop,))
                self.assertEqual(medium.disk.tell(), trial.START["A"] * trial.SECTOR + stop)
                medium.protected()
                with self.assertRaisesRegex(trial.InvalidTrial, "Incomplete"):
                    medium.verify(staged=True)
        self.assertNotEqual(trial.digest(medium.disk, trial.START["A"] * trial.SECTOR, trial.SIZE), medium.hashes["A"])
        medium.stage()
        medium.disk.seek(trial.START["A"] * trial.SECTOR + data)
        medium.disk.write(b"\0")
        with self.assertRaisesRegex(trial.InvalidTrial, "Incomplete"):
            medium.verify(staged=True)
        medium.protected()


if __name__ == "__main__":
    unittest.main()
