#!/usr/bin/env python3
"""The call stack of a profile's sample, as function names.

    import profiler_stacks
    profiler_stacks.call_stack(sample, symbols)   # outermost first

A sample holds the program counter its interrupt found, the link register
beside it, and the return addresses read from the chain of frame records,
the innermost first (core/profiler/records.hpp, frame_walk.hpp). The program
counter names the function that ran. A function that keeps a frame record
puts the address it returns to into it, so the chain names its caller and
the callers beyond. A function that keeps none, such as a leaf, leaves its
caller only in the link register, and the chain begins one caller further
out. So the link register is taken as the caller where it points outside the
function the program counter lies in and is not the chain's first return
address, which it is while a function that keeps a record has not called
another yet.

A return address points after the call, which may be past the end of the
calling function where the call is its last instruction, so it is named by
the instruction before it. An address of 0 ends a chain and names nothing.

Only Python's standard library is needed (docs/adr/0008).
"""

# The bytes from a return address back to the call it returns from: `4`, one
# AArch64 instruction.
CALL_BYTES = 4
# A return address that names no caller: `0`, which a chain's last record and
# a link register that holds nothing yet carry.
NO_ADDRESS = 0


def caller_address(return_address):
    """The address of the call RETURN_ADDRESS returns from, by which its
    caller is named."""
    return return_address - CALL_BYTES


def return_addresses(sample, symbols):
    """The return addresses of SAMPLE, a profiler_recording.Sample, that name
    its callers, the innermost first: the link register where it names a
    caller the chain does not (see the module's docstring), then the
    chain's, each without NO_ADDRESS. SYMBOLS is the
    profiler_symbols.SymbolTable the functions are found in."""
    addresses = []
    first = sample.frames[0] if sample.frames else NO_ADDRESS
    if (sample.lr != NO_ADDRESS and sample.lr != first
            and symbols.function_at(caller_address(sample.lr)) != symbols.function_at(sample.pc)):
        addresses.append(sample.lr)
    addresses.extend(address for address in sample.frames if address != NO_ADDRESS)
    return addresses


def call_stack(sample, symbols):
    """The functions of SAMPLE's call stack as names, the outermost first and
    the function the program counter lies in last, which is the order
    Perfetto takes a stack's frames in. SYMBOLS names each address
    (profiler_symbols.SymbolTable.name_at())."""
    callers = [symbols.name_at(caller_address(address)) for address in return_addresses(sample, symbols)]
    return tuple(reversed(callers)) + (symbols.name_at(sample.pc),)
