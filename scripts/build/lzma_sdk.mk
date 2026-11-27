#
# The LZMA SDK's decoder (third_party/lzma-sdk/), which the admin unpacks the
# disk systems' 7z archives with. Read by scripts/build/previous_library.mk,
# which builds it into Previous's library for a kernel and for the desktop
# simulator, and by scripts/build/host_tests.mk, which links it into the
# tests that name it in <test>.c_sources.
#
#   LZMA_SDK          the folder of its files
#   LZMA_SDK_SRCS     its C sources, relative to LZMA_SDK
#   LZMA_SDK_CFLAGS   what each build compiles them with besides its own
#                     flags: no warnings, since the files are kept as the
#                     SDK has them and the bar holds our code only
#   LZMA_SDK_INCLUDE  what a C++ source of ours that includes its header is
#                     given, as a system's include folder, so the bar holds
#                     our code and not the SDK's
#

LZMA_SDK := third_party/lzma-sdk
LZMA_SDK_SRCS := LzmaDec.c
LZMA_SDK_CFLAGS := -w
LZMA_SDK_INCLUDE := -isystem $(LZMA_SDK)
