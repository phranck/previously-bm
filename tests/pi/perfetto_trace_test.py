#!/usr/bin/env python3
"""Tests of perfetto_trace.py: numbers are varints as protobuf's encoding
guide gives them, a written trace decodes into one packet after the other,
a track says its name, parent and place, and an event refers to its names
and call stack by iids that a packet before or with it interned once.

    python3 tests/pi/perfetto_trace_test.py

The trace is decoded by a reader of the wire format of its own, written from
protobuf's encoding guide, so a writer that encodes wrongly does not pass
because the test decodes the same way. Whether Perfetto reads the fields as
meant is checked with its trace processor, as #244 describes.

Only Python's standard library is needed (docs/adr/0008).
"""

import io
import unittest

import perfetto_trace as trace

# Values and their varints from protobuf's encoding guide
# (https://protobuf.dev/programming-guides/encoding/): 1 is one byte, 150 is
# 0x96 0x01, and the largest unsigned 64-bit number takes ten bytes.
VARINTS = ((0, b"\x00"), (1, b"\x01"), (127, b"\x7f"), (128, b"\x80\x01"), (150, b"\x96\x01"),
           (2 ** 64 - 1, b"\xff\xff\xff\xff\xff\xff\xff\xff\xff\x01"))
# The wire types the reader below knows.
VARINT = 0
LEN = 2
# The reader's own view of the wire format, kept apart from the writer's
# constants: a varint's byte holds seven bits of the value and a top bit that
# says another byte follows, and a tag holds the wire type in its low three
# bits and the field's number above them.
PAYLOAD_BITS = 7
PAYLOAD_MASK = 0x7F
MORE_BYTES = 0x80
TYPE_BITS = 3
TYPE_MASK = 0x7
# The uuids of a core's track and of a child of it, and the child's rank.
CORE_TRACK = 0x10000
CHILD_TRACK = 0x10001
CHILD_RANK = 4
# A call stack, the outermost first, and one that shares its outer frames.
STACK = ("outer", "caller", "leaf")
OTHER_STACK = ("outer", "caller", "other leaf")
# The times of the events, in nanoseconds.
FIRST_TIME = 1_000
SECOND_TIME = 2_000
THIRD_TIME = 3_000


def read_varint(data, offset):
    """The varint at OFFSET in DATA, and the offset after it."""
    value = shift = 0
    while True:
        byte = data[offset]
        offset += 1
        value |= (byte & PAYLOAD_MASK) << shift
        shift += PAYLOAD_BITS
        if not byte & MORE_BYTES:
            return value, offset


def fields(data):
    """The fields of the encoded message DATA, each (number, value): an int
    for a varint, bytes for a run of bytes."""
    found = []
    offset = 0
    while offset < len(data):
        key, offset = read_varint(data, offset)
        number, wire_type = key >> TYPE_BITS, key & TYPE_MASK
        if wire_type == VARINT:
            value, offset = read_varint(data, offset)
        elif wire_type == LEN:
            length, offset = read_varint(data, offset)
            value, offset = data[offset:offset + length], offset + length
        else:
            raise AssertionError("wire type %d in a trace" % wire_type)
        found.append((number, value))
    return found


def field(data, number):
    """The values of field NUMBER in the message DATA, in their order."""
    return [value for found, value in fields(data) if found == number]


def one(data, number):
    """The one value of field NUMBER in DATA; fails where it has not one."""
    values = field(data, number)
    if len(values) != 1:
        raise AssertionError("field %d appears %d times" % (number, len(values)))
    return values[0]


def packets(writer_output):
    """The packets of a written trace, each its encoded TracePacket; every
    field of the trace is a packet."""
    found = fields(writer_output.getvalue())
    assert all(number == trace.TRACE_PACKET for number, _ in found)
    return [value for _, value in found]


class VarintTest(unittest.TestCase):
    """Numbers are encoded as protobuf's guide encodes them."""

    def test_varints(self):
        """Each value has the guide's bytes, and reads back."""
        for value, encoded in VARINTS:
            self.assertEqual(trace.varint(value), encoded)
            self.assertEqual(read_varint(encoded, 0), (value, len(encoded)))


class WriterTest(unittest.TestCase):
    """What a writer writes decodes into the packets it was asked for."""

    def setUp(self):
        self.output = io.BytesIO()
        self.writer = trace.TraceWriter(self.output)

    def test_track(self):
        """A track names its uuid and name, a child also its parent and rank,
        and a parent that orders its children says so."""
        self.writer.track(CORE_TRACK, "Core 0", ordered_children=True)
        self.writer.track(CHILD_TRACK, "Samples", parent=CORE_TRACK, rank=CHILD_RANK)
        core, child = [one(packet, trace.PACKET_TRACK_DESCRIPTOR) for packet in packets(self.output)]
        self.assertEqual((one(core, trace.TRACK_UUID), one(core, trace.TRACK_NAME)), (CORE_TRACK, b"Core 0"))
        self.assertEqual(one(core, trace.TRACK_CHILD_ORDERING), trace.CHILD_ORDERING_EXPLICIT)
        self.assertEqual(field(core, trace.TRACK_PARENT_UUID), [])
        self.assertEqual((one(child, trace.TRACK_PARENT_UUID), one(child, trace.TRACK_SIBLING_ORDER_RANK)),
                         (CORE_TRACK, CHILD_RANK))

    def test_events_and_interning(self):
        """Two slices and an instant: each event names its time, track and
        type; names, functions, frames and stacks are interned once, in the
        packet that first refers to them; the stack's frames are its
        functions from the outermost on; and only the first packet clears
        the sequence's state."""
        self.writer.slice_begin(FIRST_TIME, CHILD_TRACK, "leaf", STACK)
        self.writer.slice_end(SECOND_TIME, CHILD_TRACK)
        self.writer.slice_begin(SECOND_TIME, CHILD_TRACK, "leaf", STACK)
        self.writer.instant(THIRD_TIME, CHILD_TRACK, "other leaf")
        written = packets(self.output)
        events = [one(packet, trace.PACKET_TRACK_EVENT) for packet in written]

        self.assertEqual([one(packet, trace.PACKET_TIMESTAMP) for packet in written],
                         [FIRST_TIME, SECOND_TIME, SECOND_TIME, THIRD_TIME])
        self.assertEqual([one(event, trace.EVENT_TYPE) for event in events],
                         [trace.TYPE_SLICE_BEGIN, trace.TYPE_SLICE_END, trace.TYPE_SLICE_BEGIN, trace.TYPE_INSTANT])
        self.assertTrue(all(one(event, trace.EVENT_TRACK_UUID) == CHILD_TRACK for event in events))
        self.assertTrue(all(one(packet, trace.PACKET_SEQUENCE_ID) == trace.SEQUENCE_ID for packet in written))
        self.assertEqual([one(packet, trace.PACKET_SEQUENCE_FLAGS) for packet in written],
                         [trace.SEQ_INCREMENTAL_STATE_CLEARED | trace.SEQ_NEEDS_INCREMENTAL_STATE]
                         + [trace.SEQ_NEEDS_INCREMENTAL_STATE] * 3)
        self.assertEqual(field(events[1], trace.EVENT_NAME_IID), [])

        interned = [field(packet, trace.PACKET_INTERNED_DATA) for packet in written]
        self.assertEqual([len(data) for data in interned], [1, 0, 0, 1])
        first = interned[0][0]
        names = {one(entry, trace.INTERNED_IID): one(entry, trace.EVENT_NAME_NAME)
                 for entry in field(first, trace.INTERNED_EVENT_NAMES)}
        functions = {one(entry, trace.INTERNED_IID): one(entry, trace.INTERNED_STRING_STR)
                     for entry in field(first, trace.INTERNED_FUNCTION_NAMES)}
        frames = {one(entry, trace.INTERNED_IID): one(entry, trace.FRAME_FUNCTION_NAME_ID)
                  for entry in field(first, trace.INTERNED_FRAMES)}
        stacks = {one(entry, trace.INTERNED_IID): field(entry, trace.CALLSTACK_FRAME_IDS)
                  for entry in field(first, trace.INTERNED_CALLSTACKS)}
        self.assertEqual(names[one(events[0], trace.EVENT_NAME_IID)], b"leaf")
        stack = stacks[one(events[0], trace.EVENT_CALLSTACK_IID)]
        self.assertEqual(tuple(functions[frames[frame]].decode() for frame in stack), STACK)
        self.assertEqual(one(events[2], trace.EVENT_CALLSTACK_IID), one(events[0], trace.EVENT_CALLSTACK_IID))
        self.assertEqual(one(events[2], trace.EVENT_NAME_IID), one(events[0], trace.EVENT_NAME_IID))

        last = interned[3][0]
        self.assertEqual([one(entry, trace.EVENT_NAME_NAME) for entry in field(last, trace.INTERNED_EVENT_NAMES)],
                         [b"other leaf"])
        self.assertEqual(field(last, trace.INTERNED_FUNCTION_NAMES), [])

    def test_shared_frames(self):
        """A second stack that shares outer functions interns only its new
        function and frame, and refers to the shared frames by their iids."""
        self.writer.slice_begin(FIRST_TIME, CHILD_TRACK, "leaf", STACK)
        self.writer.slice_begin(SECOND_TIME, CHILD_TRACK, "other leaf", OTHER_STACK)
        second = one(packets(self.output)[1], trace.PACKET_INTERNED_DATA)
        self.assertEqual([one(entry, trace.INTERNED_STRING_STR)
                          for entry in field(second, trace.INTERNED_FUNCTION_NAMES)], [b"other leaf"])
        self.assertEqual(len(field(second, trace.INTERNED_FRAMES)), 1)
        frame_ids = field(one(second, trace.INTERNED_CALLSTACKS), trace.CALLSTACK_FRAME_IDS)
        self.assertEqual(frame_ids[:2], [trace.FIRST_IID, trace.FIRST_IID + 1])
        self.assertEqual(self.writer.packets, 2)


if __name__ == "__main__":
    unittest.main()
