#!/usr/bin/env python3
"""Reads a recording of a test kernel's profiler, as GET /api/test/profile
answers it and tests/pi/profiler.py keeps it.

    import profiler_recording
    recording = profiler_recording.read(data)
    for record in profiler_recording.records(recording.cores[0]):
        ...

A recording is a header and then each core's records, core 0's first
(core/profiler/recording.hpp). The header names the kernel's commit, the
board, the clock the records' times count in, the sampling period, each
core's figures and the marks' names. A record is a run of 32-bit words whose
first word, the head, holds its length, its kind and, for a mark, the step it
marks and its lane (core/profiler/records.hpp). The reader steps from one
record to the next by the length and passes over a kind it does not know, as
the format intends.

core/profiler/recording_fixture_test writes a recording with the kernel's own
writers, and tests/pi/profiler_recording_test.py holds this reader to it, so
the layout here cannot drift from the kernel's unnoticed.

Only Python's standard library is needed (docs/adr/0008).
"""

import array
import dataclasses
import enum
import struct
import sys

# The characters a recording begins with (kMagic in core/profiler/recording.hpp).
MAGIC = b"PRVP"
# The version of the layout this reader reads (kFormatVersion): `1`. A
# recording of any other is refused.
FORMAT_VERSION = 1
# The header up to the cores' figures (kFixedBytes, 96 bytes): the magic, the
# version, the header's length, the number of cores, the number of marks and
# the period as 32-bit numbers, the clock's frequency as a 64-bit one, and the
# commit and the board as texts of TEXT_BYTES. Every number is little-endian.
FIXED_LAYOUT = struct.Struct("<4sIIIIIQ32s32s")
# One core's figures (kCoreBytes, 24 bytes): the words it wrote and the records
# it gave up as 64-bit numbers, the words of its records in the recording and
# the emulated CPU its samples name as 32-bit ones.
CORE_LAYOUT = struct.Struct("<QQII")
# The bytes of a text in the header, the commit, the board and each mark's
# name (kTextBytes): `32`. A shorter text is followed by NUL characters.
TEXT_BYTES = 32
# The character that fills a text's field after it.
TEXT_FILL = b"\0"
# How a text's bytes are read: UTF-8, with a byte that is none replaced.
TEXT_ENCODING = "utf-8"
TEXT_ERRORS = "replace"
# The bytes of a record's word: `4`.
WORD_BYTES = 4
# The type code of an array of words (array.array): unsigned 32-bit.
WORD_TYPE = "I"
# The byte order of the recording's words, which the host's is compared with.
RECORDING_BYTE_ORDER = "little"

# The bits of a head that hold the record's length in words (kLengthMask):
# the low eight.
LENGTH_MASK = 0xFF
# Where the kind lies in a head (kKindShift) and its bits (kKindMask).
KIND_SHIFT = 8
KIND_MASK = 0xFF
# Where a mark's identifier lies in a head (kMarkShift) and its bits (kMarkMask).
MARK_SHIFT = 16
MARK_MASK = 0xFF
# Where a mark's lane lies in a head (kLaneShift); it takes the top eight bits.
LANE_SHIFT = 24
# The bits of a word (kWordBits): `32`, by which a time's high word is shifted.
WORD_BITS = 32
# The word of a record that holds the low half of its time (kTicksLowWord),
# and the one that holds the high half (kTicksHighWord).
TICKS_LOW_WORD = 1
TICKS_HIGH_WORD = 2
# The words of a sample that hold the kernel's program counter (kPcWord), the
# link register (kLrWord) and the emulated CPU's program counter
# (kGuestPcWord).
PC_WORD = 3
LR_WORD = 4
GUEST_PC_WORD = 5
# The words every sample has before its return addresses (kSampleFixedWords):
# `6`, which is also where the first of them lies.
SAMPLE_FIXED_WORDS = 6
# The most return addresses a sample holds (kFramesMax): `16`.
FRAMES_MAX = 16
# The words of a mark (kMarkWords): `3`, the head and the time.
MARK_WORDS = 3


class Kind(enum.IntEnum):
    """What a record is (RecordKind in core/profiler/records.hpp)."""

    SAMPLE = 1
    """Where a core was when its sampling interrupt came."""
    MARK_BEGIN = 2
    """A step begins on the core."""
    MARK_END = 3
    """The step that began ends."""
    MARK_INSTANT = 4
    """A single moment, with no step around it."""


# The kinds that are marks, whose records are MARK_WORDS long.
MARK_KINDS = frozenset((Kind.MARK_BEGIN, Kind.MARK_END, Kind.MARK_INSTANT))


class GuestCpu(enum.IntEnum):
    """The emulated CPU whose program counter a core's samples hold (GuestCpu
    in core/profiler/recording.hpp)."""

    NONE = 0
    """The core runs no emulated CPU, and its samples hold 0 there."""
    M68K = 1
    """The NeXT's m68k."""
    I860 = 2
    """The NeXTdimension's i860."""


class RecordingError(Exception):
    """A recording this reader cannot read, with a message that says why."""


@dataclasses.dataclass(frozen=True)
class Sample:
    """Where a core was when its sampling interrupt came.

    TICKS is the clock's count at the interrupt, PC the kernel's program
    counter the interrupt found and LR the link register beside it. GUEST_PC
    is the emulated CPU's program counter, 0 where the core runs none. FRAMES
    are the return addresses read from the chain of frame records, the
    innermost first, as many as the walk found.
    """

    ticks: int
    pc: int
    lr: int
    guest_pc: int
    frames: tuple


@dataclasses.dataclass(frozen=True)
class Mark:
    """A mark of a step: its begin, its end, or a single moment.

    KIND is one of MARK_KINDS, TICKS the clock's count at the mark, MARK the
    step's identifier, an index into Recording.marks, and LANE the lane the
    step runs in, 0 where steps of its kind never overlap.
    """

    kind: Kind
    ticks: int
    mark: int
    lane: int


@dataclasses.dataclass(frozen=True)
class Core:
    """One core's figures and records.

    WORDS_WRITTEN counts the words of every record the core wrote since the
    recording began, those it gave up included. RECORDS_OVERWRITTEN counts the
    records that gave way to newer ones in its full ring. GUEST is the
    emulated CPU its samples name. WORDS holds the words of the records it
    kept, the oldest first, which records() reads.
    """

    words_written: int
    records_overwritten: int
    guest: GuestCpu
    words: array.array


@dataclasses.dataclass(frozen=True)
class Recording:
    """A whole recording: what its header says and each core's records.

    COMMIT is the kernel's commit as its banner names it, BOARD the board's
    name such as "Raspberry Pi 5", CLOCK_HZ the counts a second of the clock
    the records' times are in, PERIOD_US the time between two samples of a
    core in microseconds, MARKS the marks' names by their identifiers, and
    CORES each core's Core, core 0's first.
    """

    commit: str
    board: str
    clock_hz: int
    period_us: int
    marks: tuple
    cores: tuple


def text(raw):
    """A text field of the header, RAW, without the NULs after it."""
    return raw.rstrip(TEXT_FILL).decode(TEXT_ENCODING, TEXT_ERRORS)


def header_bytes(cores, marks):
    """The length of a header that names CORES cores and MARKS marks
    (HeaderBytes() in core/profiler/recording.hpp)."""
    return FIXED_LAYOUT.size + cores * CORE_LAYOUT.size + marks * TEXT_BYTES


def core_words(data):
    """DATA, a core's records as bytes, as an array of words in the host's
    order."""
    words = array.array(WORD_TYPE)
    words.frombytes(data)
    if sys.byteorder != RECORDING_BYTE_ORDER:
        words.byteswap()
    return words


def read(data):
    """The Recording DATA, the bytes of a whole recording, holds.

    Raises RecordingError for bytes that are not a recording of
    FORMAT_VERSION: another start than MAGIC, another version, a header whose
    length is not what its cores and marks take, a clock of 0 counts a
    second, or a length that is not the header and the words its cores
    hold."""
    if len(data) < FIXED_LAYOUT.size:
        raise RecordingError("%d bytes are shorter than a recording's header" % len(data))
    magic, version, length, cores, marks, period_us, clock_hz, commit, board = FIXED_LAYOUT.unpack_from(data, 0)
    if magic != MAGIC:
        raise RecordingError("a recording begins with %r, not %r" % (MAGIC, magic))
    if version != FORMAT_VERSION:
        raise RecordingError("the recording's layout is version %d, and this reader reads %d"
                             % (version, FORMAT_VERSION))
    if length != header_bytes(cores, marks) or length > len(data):
        raise RecordingError("a header of %d cores and %d marks is %d bytes long, not %d, within %d bytes"
                             % (cores, marks, header_bytes(cores, marks), length, len(data)))
    if clock_hz == 0:
        raise RecordingError("the recording names a clock of 0 counts a second, so its times are no times")
    figures = [CORE_LAYOUT.unpack_from(data, FIXED_LAYOUT.size + index * CORE_LAYOUT.size) for index in range(cores)]
    names_at = FIXED_LAYOUT.size + cores * CORE_LAYOUT.size
    names = tuple(text(data[names_at + index * TEXT_BYTES:names_at + (index + 1) * TEXT_BYTES])
                  for index in range(marks))
    held = sum(words_held for _, _, words_held, _ in figures) * WORD_BYTES
    if length + held != len(data):
        raise RecordingError("the header says the cores hold %d bytes after its %d, and the recording has %d"
                             % (held, length, len(data) - length))
    read_cores = []
    offset = length
    for words_written, overwritten, words_held, guest in figures:
        end = offset + words_held * WORD_BYTES
        read_cores.append(Core(words_written, overwritten, GuestCpu(guest), core_words(data[offset:end])))
        offset = end
    return Recording(text(commit), text(board), clock_hz, period_us, names, tuple(read_cores))


def records(core):
    """Yields CORE's records in the order it wrote them, each a Sample or a
    Mark; a record of a kind this reader does not know is passed over.

    Raises RecordingError, once the records before it are yielded, for a
    record whose head states no length, one that reaches past the core's
    words, a sample shorter than SAMPLE_FIXED_WORDS or with more than
    FRAMES_MAX return addresses, and a mark that is not MARK_WORDS long."""
    words = core.words
    index = 0
    while index < len(words):
        head = words[index]
        length = head & LENGTH_MASK
        kind = (head >> KIND_SHIFT) & KIND_MASK
        if length == 0 or index + length > len(words):
            raise RecordingError("the record at word %d of %d states a length of %d words"
                                 % (index, len(words), length))
        if kind == Kind.SAMPLE:
            if not SAMPLE_FIXED_WORDS <= length <= SAMPLE_FIXED_WORDS + FRAMES_MAX:
                raise RecordingError("the sample at word %d is %d words long" % (index, length))
            yield Sample(words[index + TICKS_LOW_WORD] | words[index + TICKS_HIGH_WORD] << WORD_BITS,
                         words[index + PC_WORD], words[index + LR_WORD], words[index + GUEST_PC_WORD],
                         tuple(words[index + SAMPLE_FIXED_WORDS:index + length]))
        elif kind in MARK_KINDS:
            if length != MARK_WORDS:
                raise RecordingError("the mark at word %d is %d words long" % (index, length))
            yield Mark(Kind(kind), words[index + TICKS_LOW_WORD] | words[index + TICKS_HIGH_WORD] << WORD_BITS,
                       (head >> MARK_SHIFT) & MARK_MASK, head >> LANE_SHIFT)
        index += length
