#
# The bar for code quality (docs/building-and-testing.md, "C and C++"), in one place
# for the kernels (scripts/build/kernel.mk) and the host tests
# (scripts/build/host_tests.mk).
#

# C++20, so buffers are handed on as std::span, the C++ Core Guidelines'
# view of one.
PRVSLY_CXX_STANDARD := -std=c++20

# Every warning that tells something, each an error. In C++ GCC leaves sign
# changes out of -Wconversion unless -Wsign-conversion is given.
PRVSLY_BAR_WARNINGS := -Wall -Wextra -Werror -Wshadow -Wconversion -Wsign-conversion

# AddressSanitizer and UndefinedBehaviorSanitizer, each stopping the program
# at its first report, so a test with one fails.
PRVSLY_SANITIZERS := address,undefined
PRVSLY_SANITIZER_FLAGS := -fsanitize=$(PRVSLY_SANITIZERS) \
                          -fno-sanitize-recover=$(PRVSLY_SANITIZERS) -fno-omit-frame-pointer
