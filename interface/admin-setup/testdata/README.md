# Test data of `interface/admin-setup`

The host tests `seven_zip_test` and `disk_unpacker_test` read these files from the tree's root.

## The systems' archives, in part

Each `<identifier>.7z-tail` belongs to one of the six systems `interface/admin-disks/known_systems.hpp` lists. It holds two parts of that system's archive as archive.org serves it. The first part is the archive's 32-byte signature header. The second part is everything from the start of the packed header to the archive's end: the packed header and the next header that describes it. The packed files between the two parts are left out, so each file has about four hundred bytes instead of tens of megabytes.

The next header gives where the packed header starts, as the position of its one packed stream. A file was written as the archive's first 32 bytes followed by its bytes from 32 plus that position to the end:

```python
offset, size, _ = struct.unpack("<QQI", data[12:32])
head = data[32 + offset:32 + offset + size]   # 0x17, 0x06, then the position
tail = data[:32] + data[32 + position:]
```

The values the tests expect of each disk (its CRC, the bytes of block 0 ahead of it, and the packed size of block 0) are what `7z l -slt` of p7zip 17.05 lists for the whole archive.

Each `<identifier>-mirror.7z-tail` holds the same two parts of that system's archive on the own mirror, `https://nextfiles.previous.li/systems/<identifier>.7z`, taken the same way. Those archives hold the three ROMs in block 0 and the same disk alone in block 1, packed with LZMA and a 64 MiB dictionary.

## The small archives

`small-system.7z` was made with p7zip 17.05 from three files, in this order:

- `first.txt`: `lead text\n` 100 times, 1000 bytes.
- `last.txt`: `tail\n` 20 times, 100 bytes.
- `system.dd`: 98304 bytes, where the byte at offset `i` is `((i % 1000) * 13 + i // 4096) & 0xFF`.

```bash
7z a -m0=LZMA:d=4k -ms=on -mhc=on small-system.7z first.txt last.txt system.dd
```

Its one block is solid LZMA with a 4 KiB dictionary, so the disk follows 1100 bytes of text in the block, and its header is packed as the systems' headers are.

`two-disks.7z` was made the same way from `system.dd` and `other.dd`, a second copy of it, to show that an archive with two disks is refused.
