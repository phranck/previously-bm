#!/usr/bin/env python3
"""Writes a trace in Perfetto's native protobuf format, packet by packet.

    import perfetto_trace
    with open(path, "wb") as output:
        writer = perfetto_trace.TraceWriter(output)
        writer.track(CORE, "Core 0", ordered_children=True)
        writer.track(SAMPLES, "Samples", parent=CORE, rank=0)
        writer.slice_begin(nanoseconds, SAMPLES, "leaf", ("outer", "caller", "leaf"))
        writer.slice_end(nanoseconds, SAMPLES)
        writer.instant(nanoseconds, SAMPLES, "a moment")

A trace file is a sequence of TracePacket messages, each written as a field
of a Trace, so the file is a Trace that is never held whole. A track is a
packet with a TrackDescriptor, and an event a packet with a TrackEvent on a
track. Event names, function names, frames and call stacks are interned: each
is written once, in the packet that first refers to it, and referred to by
its iid after. All events lie on one packet sequence, whose first packet
clears its incremental state.

Only the messages and fields this writer needs are encoded, with the field
numbers of Perfetto's protos at the release v59.1
(https://github.com/google/perfetto/tree/v59.1/protos/perfetto/trace),
whose file and line each constant names. A trace written here is read with
Perfetto's trace processor in the check #244 describes.

Only Python's standard library is needed (docs/adr/0008).
"""

# The protobuf wire types this writer uses: a varint, and a run of bytes after
# its length (https://protobuf.dev/programming-guides/encoding/).
WIRE_VARINT = 0
WIRE_LEN = 2
# How far a field's number is shifted above its wire type in its tag: `3`.
FIELD_SHIFT = 3
# A varint's bytes each hold seven bits of the value, the lowest first, and
# all but the last have the top bit set.
VARINT_PAYLOAD_BITS = 7
VARINT_PAYLOAD_MASK = 0x7F
VARINT_CONTINUES = 0x80

# Trace: `repeated TracePacket packet = 1` (trace.proto:29).
TRACE_PACKET = 1
# TracePacket's fields (trace_packet.proto): timestamp (:138), track_event
# (:153), track_descriptor (:154), trusted_packet_sequence_id (:369),
# interned_data (:381) and sequence_flags (:409).
PACKET_TIMESTAMP = 8
PACKET_TRACK_EVENT = 11
PACKET_TRACK_DESCRIPTOR = 60
PACKET_SEQUENCE_ID = 10
PACKET_INTERNED_DATA = 12
PACKET_SEQUENCE_FLAGS = 13
# The sequence flags (trace_packet.proto:400 and :407): the packet clears the
# sequence's incremental state, and the packet needs that state.
SEQ_INCREMENTAL_STATE_CLEARED = 1
SEQ_NEEDS_INCREMENTAL_STATE = 2
# TrackDescriptor's fields (track_descriptor.proto): uuid (:49), name (:133),
# parent_uuid (:73), child_ordering (:212) and sibling_order_rank (:228), and
# the ordering by the children's ranks, EXPLICIT (:210).
TRACK_UUID = 1
TRACK_NAME = 2
TRACK_PARENT_UUID = 5
TRACK_CHILD_ORDERING = 11
TRACK_SIBLING_ORDER_RANK = 12
CHILD_ORDERING_EXPLICIT = 3
# TrackEvent's fields (track_event.proto): type (:171), name_iid (:123),
# track_uuid (:178) and callstack_iid (:303), and the types of an event
# (:150, :151 and :155).
EVENT_TYPE = 9
EVENT_NAME_IID = 10
EVENT_TRACK_UUID = 11
EVENT_CALLSTACK_IID = 56
TYPE_SLICE_BEGIN = 1
TYPE_SLICE_END = 2
TYPE_INSTANT = 3
# InternedData's fields (interned_data.proto): event_names (:78),
# function_names (:100), frames (:104) and callstacks (:106).
INTERNED_EVENT_NAMES = 2
INTERNED_FUNCTION_NAMES = 5
INTERNED_FRAMES = 6
INTERNED_CALLSTACKS = 7
# The iid of every interned message is its field 1: EventName
# (track_event.proto:539), InternedString (profile_common.proto:30), Frame
# (:132) and Callstack (:190).
INTERNED_IID = 1
# EventName's name (track_event.proto:540), InternedString's str
# (profile_common.proto:33), Frame's function_name_id (:136) and Callstack's
# frame_ids (:192), a repeated field written one value at a time, as proto2
# declares it without packing.
EVENT_NAME_NAME = 2
INTERNED_STRING_STR = 2
FRAME_FUNCTION_NAME_ID = 2
CALLSTACK_FRAME_IDS = 2
# The first iid of an index: `1`, since 0 means "not set" (interned_data.proto:41).
FIRST_IID = 1
# The packet sequence every event is written on: `1`; any number but 0, which
# denotes none (trace_packet.proto:366).
SEQUENCE_ID = 1
# How a text is written: UTF-8.
TEXT_ENCODING = "utf-8"


def varint(value):
    """VALUE, an int from 0 to 2**64 - 1, as a protobuf varint."""
    encoded = bytearray()
    while value > VARINT_PAYLOAD_MASK:
        encoded.append(value & VARINT_PAYLOAD_MASK | VARINT_CONTINUES)
        value >>= VARINT_PAYLOAD_BITS
    encoded.append(value)
    return bytes(encoded)


def tag(field, wire_type):
    """The tag of field number FIELD with WIRE_TYPE."""
    return varint(field << FIELD_SHIFT | wire_type)


def number_field(field, value):
    """Field FIELD holding the unsigned number VALUE."""
    return tag(field, WIRE_VARINT) + varint(value)


def bytes_field(field, data):
    """Field FIELD holding DATA, bytes, or an encoded message."""
    return tag(field, WIRE_LEN) + varint(len(data)) + data


def text_field(field, text):
    """Field FIELD holding TEXT as TEXT_ENCODING."""
    return bytes_field(field, text.encode(TEXT_ENCODING))


class InterningIndex:
    """One index of interned values: each value's iid, from FIRST_IID on in
    the order they come, and the values that have none in a packet yet."""

    def __init__(self):
        self.iids = {}
        self.new = []

    def iid(self, value):
        """The iid of VALUE, a new one where it has none yet."""
        found = self.iids.get(value)
        if found is None:
            found = self.iids[value] = len(self.iids) + FIRST_IID
            self.new.append((found, value))
        return found

    def take_new(self):
        """The (iid, value) pairs added since the last call, which leave the
        list of new ones."""
        new, self.new = self.new, []
        return new


class TraceWriter:
    """Writes a trace's packets to a binary file, one at a time."""

    def __init__(self, output):
        """A writer to OUTPUT, a file open for writing bytes."""
        self.output = output
        self.event_names = InterningIndex()
        self.function_names = InterningIndex()
        self.frames = InterningIndex()
        self.callstacks = InterningIndex()
        self.sequence_started = False
        self.packets = 0

    def write_packet(self, packet):
        """Writes PACKET, an encoded TracePacket, as the Trace's next one."""
        self.output.write(bytes_field(TRACE_PACKET, packet))
        self.packets += 1

    def track(self, uuid, name, parent=None, rank=None, ordered_children=False):
        """Writes a track's descriptor: UUID, a number no other track has, and
        NAME. A PARENT's uuid nests it under that track, RANK places it among
        its siblings where the parent orders its children, and
        ORDERED_CHILDREN makes this track order its own by their ranks."""
        descriptor = number_field(TRACK_UUID, uuid) + text_field(TRACK_NAME, name)
        if parent is not None:
            descriptor += number_field(TRACK_PARENT_UUID, parent)
        if ordered_children:
            descriptor += number_field(TRACK_CHILD_ORDERING, CHILD_ORDERING_EXPLICIT)
        if rank is not None:
            descriptor += number_field(TRACK_SIBLING_ORDER_RANK, rank)
        self.write_packet(bytes_field(PACKET_TRACK_DESCRIPTOR, descriptor))

    def slice_begin(self, timestamp, track, name, stack=None):
        """Begins a slice called NAME on TRACK at TIMESTAMP, in nanoseconds,
        with the call stack STACK, function names from the outermost to the
        innermost, where it has one."""
        self.event(timestamp, track, TYPE_SLICE_BEGIN, name, stack)

    def slice_end(self, timestamp, track):
        """Ends the innermost slice open on TRACK at TIMESTAMP."""
        self.event(timestamp, track, TYPE_SLICE_END)

    def instant(self, timestamp, track, name):
        """Writes a moment called NAME on TRACK at TIMESTAMP."""
        self.event(timestamp, track, TYPE_INSTANT, name)

    def event(self, timestamp, track, event_type, name=None, stack=None):
        """Writes a TrackEvent of EVENT_TYPE on TRACK at TIMESTAMP, with NAME
        and STACK where given, together with what it interns first."""
        fields = number_field(EVENT_TYPE, event_type) + number_field(EVENT_TRACK_UUID, track)
        if name is not None:
            fields += number_field(EVENT_NAME_IID, self.event_names.iid(name))
        if stack is not None:
            fields += number_field(EVENT_CALLSTACK_IID, self.callstack_iid(stack))
        packet = (number_field(PACKET_TIMESTAMP, timestamp) + bytes_field(PACKET_TRACK_EVENT, fields)
                  + number_field(PACKET_SEQUENCE_ID, SEQUENCE_ID))
        interned = self.take_interned()
        if interned:
            packet += bytes_field(PACKET_INTERNED_DATA, interned)
        flags = SEQ_NEEDS_INCREMENTAL_STATE
        if not self.sequence_started:
            flags |= SEQ_INCREMENTAL_STATE_CLEARED
            self.sequence_started = True
        self.write_packet(packet + number_field(PACKET_SEQUENCE_FLAGS, flags))

    def callstack_iid(self, stack):
        """The iid of the call stack STACK, function names from the outermost
        to the innermost; each function has one frame."""
        return self.callstacks.iid(tuple(self.frames.iid(self.function_names.iid(name)) for name in stack))

    def take_interned(self):
        """The encoded InternedData of everything interned since the last
        packet; empty where nothing was."""
        data = b""
        for iid, name in self.event_names.take_new():
            data += bytes_field(INTERNED_EVENT_NAMES,
                                number_field(INTERNED_IID, iid) + text_field(EVENT_NAME_NAME, name))
        for iid, name in self.function_names.take_new():
            data += bytes_field(INTERNED_FUNCTION_NAMES,
                                number_field(INTERNED_IID, iid) + text_field(INTERNED_STRING_STR, name))
        for iid, name_iid in self.frames.take_new():
            data += bytes_field(INTERNED_FRAMES,
                                number_field(INTERNED_IID, iid) + number_field(FRAME_FUNCTION_NAME_ID, name_iid))
        for iid, frame_iids in self.callstacks.take_new():
            data += bytes_field(INTERNED_CALLSTACKS, number_field(INTERNED_IID, iid)
                                + b"".join(number_field(CALLSTACK_FRAME_IDS, frame) for frame in frame_iids))
        return data
