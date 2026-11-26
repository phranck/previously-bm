# LZMA SDK decoder

`LzmaDec.c`, `LzmaDec.h`, `7zTypes.h`, `Compiler.h` and `Precomp.h` come unchanged from the `C/` folder of the LZMA SDK 26.06 by Igor Pavlov, the archive `lzma2606.7z` of the 7-Zip release `26.06` at `https://github.com/ip7z/7zip/releases/download/26.06/lzma2606.7z`, whose SHA-256 is `1d9da340870b12712e9068be178a4436fbad785486b62aed6e2aa88ea1e3bb65`.

The LZMA SDK is in the public domain, as its `DOC/lzma-sdk.txt` says. That notice is in `card/licenses/lzma-sdk.txt`.

Previously uses the decoder alone. It unpacks the disk systems' 7z archives, whose container the admin reads itself in `interface/admin-setup/`.
