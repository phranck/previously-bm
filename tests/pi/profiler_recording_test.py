#!/usr/bin/env python3
"""Tests of profiler_recording.py: it reads a recording that the kernel's
own writers made as they wrote it, a core's ring that gave records up and
wrapped included, and refuses bytes that are not a recording it can read.

    python3 tests/pi/profiler_recording_test.py

The recording comes from core/profiler/recording_fixture_test, which this
test builds with scripts/build/host_tests.mk and runs with --write. It writes
the recording and, beside it, every record it wrote as JSON, so the expected
records are the writer's own.

Only Python's standard library is needed (docs/adr/0008).
"""

import json
import os
import struct
import subprocess
import tempfile
import unittest

import profiler_recording
from profiler_recording import Kind, Mark, RecordingError, Sample
import testloop  # noqa: F401,I100 (puts scripts/build on the path)
import make_environment  # noqa: E402,I100 (scripts/build)

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
# The host test that writes the recording, as host_tests.mk names its program.
FIXTURE = "build/host/core/profiler/recording_fixture_test"
# The option that makes it write the recording to the path after it, and what
# it appends to that path for the JSON of the records.
WRITE_OPTION = "--write"
JSON_SUFFIX = ".json"
# make is run without the job server of a make this test may run under, whose
# descriptors Python closes (make_environment.py).
MAKE_ENV = make_environment.without_parent_make()
# The byte of the header that holds the version's low byte: right after the
# four characters of the magic.
VERSION_OFFSET = 4
# Where the header holds the clock's frequency, and its bytes (`24` and `8`,
# core/profiler/recording.hpp).
CLOCK_OFFSET = 24
CLOCK_BYTES = 8
# A head of a record of a kind no reader knows (bits 8 to 15 hold 0x7F), three
# words long, which a reader steps over.
UNKNOWN_KIND_HEAD = 0x7F03


def written_record(record):
    """RECORD, a record of the fixture's JSON, as the Sample or Mark the
    reader yields for it."""
    if record["kind"] == Kind.SAMPLE:
        return Sample(record["ticks"], record["pc"], record["lr"], record["guest_pc"], tuple(record["frames"]))
    return Mark(Kind(record["kind"]), record["ticks"], record["mark"], record["lane"])


class RecordingFixture:
    """The recording core/profiler/recording_fixture_test writes, built and
    run once for every test: DATA holds its bytes and WRITTEN its JSON."""

    data = None
    written = None

    @classmethod
    def load(cls):
        """Builds the fixture's program, runs it with WRITE_OPTION into a
        folder of its own and keeps what it wrote."""
        if cls.data is not None:
            return
        subprocess.run(["make", "-s", "-f", "scripts/build/host_tests.mk", FIXTURE], cwd=ROOT, env=MAKE_ENV,
                       check=True, stdout=subprocess.DEVNULL)
        with tempfile.TemporaryDirectory(prefix="previously-profile-") as folder:
            path = os.path.join(folder, "fixture.profile")
            subprocess.run([os.path.join(ROOT, FIXTURE), WRITE_OPTION, path], check=True, stdout=subprocess.DEVNULL)
            with open(path, "rb") as recording:
                cls.data = recording.read()
            with open(path + JSON_SUFFIX, encoding="utf-8") as description:
                cls.written = json.load(description)


class ReadingTest(unittest.TestCase):
    """The reader finds in a recording what the kernel's writers put there."""

    @classmethod
    def setUpClass(cls):
        RecordingFixture.load()

    def test_header(self):
        """The header's commit, board, clock, period and marks are the writer's."""
        recording = profiler_recording.read(RecordingFixture.data)
        written = RecordingFixture.written
        self.assertEqual((recording.commit, recording.board, recording.clock_hz, recording.period_us),
                         (written["commit"], written["board"], written["clock_hz"], written["period_us"]))
        self.assertEqual(recording.marks, tuple(written["marks"]))

    def test_core_figures(self):
        """Each core's figures and emulated CPU are the writer's, and its words
        are the words it held."""
        recording = profiler_recording.read(RecordingFixture.data)
        self.assertEqual(len(recording.cores), len(RecordingFixture.written["cores"]))
        for core, written in zip(recording.cores, RecordingFixture.written["cores"]):
            self.assertEqual((core.words_written, core.records_overwritten, int(core.guest), len(core.words)),
                             (written["words_written"], written["records_overwritten"], written["guest"],
                              written["words_held"]))

    def test_records(self):
        """Each core's records are those it wrote after the ones its ring gave
        up, in their order, across the room's end too."""
        recording = profiler_recording.read(RecordingFixture.data)
        for core, written in zip(recording.cores, RecordingFixture.written["cores"]):
            kept = written["records"][written["records_overwritten"]:]
            self.assertEqual(list(profiler_recording.records(core)), [written_record(record) for record in kept])

    def test_the_fixture_covers_the_cases(self):
        """The fixture has a core that gave records up, a sample without a
        return address and one with every place filled, a mark in a lane, an
        instant and an emulated CPU, so the tests above read each of them."""
        recording = profiler_recording.read(RecordingFixture.data)
        read = [record for core in recording.cores for record in profiler_recording.records(core)]
        samples = [record for record in read if isinstance(record, Sample)]
        marks = [record for record in read if isinstance(record, Mark)]
        self.assertTrue(any(core.records_overwritten for core in recording.cores))
        self.assertTrue(any(not sample.frames for sample in samples))
        self.assertTrue(any(len(sample.frames) == profiler_recording.FRAMES_MAX for sample in samples))
        self.assertTrue(any(sample.guest_pc for sample in samples))
        self.assertTrue(any(mark.lane for mark in marks))
        self.assertTrue(any(mark.kind == Kind.MARK_INSTANT for mark in marks))
        self.assertTrue(any(sample.ticks >> profiler_recording.WORD_BITS for sample in samples))


class RefusalTest(unittest.TestCase):
    """Bytes that are not a recording this reader can read are refused, with
    a reason."""

    @classmethod
    def setUpClass(cls):
        RecordingFixture.load()

    def test_another_magic(self):
        """A recording that does not begin with MAGIC is refused."""
        with self.assertRaises(RecordingError):
            profiler_recording.read(b"XRVP" + RecordingFixture.data[len(profiler_recording.MAGIC):])

    def test_another_version(self):
        """A recording of another layout version is refused."""
        data = bytearray(RecordingFixture.data)
        data[VERSION_OFFSET] += 1
        with self.assertRaises(RecordingError):
            profiler_recording.read(bytes(data))

    def test_no_clock(self):
        """A recording whose clock counts 0 times a second is refused, since
        its times cannot be turned into seconds."""
        data = bytearray(RecordingFixture.data)
        data[CLOCK_OFFSET:CLOCK_OFFSET + CLOCK_BYTES] = bytes(CLOCK_BYTES)
        with self.assertRaises(RecordingError):
            profiler_recording.read(bytes(data))

    def test_cut_short(self):
        """A recording without its last word, or shorter than a header, is
        refused."""
        with self.assertRaises(RecordingError):
            profiler_recording.read(RecordingFixture.data[:-profiler_recording.WORD_BYTES])
        with self.assertRaises(RecordingError):
            profiler_recording.read(RecordingFixture.data[:profiler_recording.FIXED_LAYOUT.size - 1])

    def test_record_past_the_end(self):
        """A record whose head reaches past its core's words, and one whose
        head states no length, are refused once the records before it are
        read."""
        for head in (profiler_recording.MARK_WORDS + 1 | Kind.MARK_BEGIN << profiler_recording.KIND_SHIFT,
                     Kind.MARK_BEGIN << profiler_recording.KIND_SHIFT):
            core = profiler_recording.Core(0, 0, profiler_recording.GuestCpu.NONE,
                                           profiler_recording.core_words(struct.pack("<3I", head, 0, 0)))
            with self.assertRaises(RecordingError):
                list(profiler_recording.records(core))

    def test_unknown_kind_is_passed_over(self):
        """A record of a kind the reader does not know is stepped over by its
        length, and the record after it is read."""
        mark = Kind.MARK_INSTANT << profiler_recording.KIND_SHIFT | profiler_recording.MARK_WORDS
        core = profiler_recording.Core(0, 0, profiler_recording.GuestCpu.NONE, profiler_recording.core_words(
            struct.pack("<6I", UNKNOWN_KIND_HEAD, 1, 2, mark, 7, 0)))
        self.assertEqual(list(profiler_recording.records(core)), [Mark(Kind.MARK_INSTANT, 7, 0, 0)])


if __name__ == "__main__":
    unittest.main()
