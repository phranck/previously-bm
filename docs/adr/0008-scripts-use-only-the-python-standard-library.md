# The scripts use only Python's standard library

The scripts that build, check and test the kernel (`scripts/` and `tests/`) need nothing but `python3`. No package is installed with pip and no virtual environment is set up, so a fresh checkout builds on a Mac or on Linux with the toolchain and `python3` alone.

## Consequences

- The tools under `design/` that draw pictures and faces are the exception, because they read and write image and font files the standard library cannot. They run only when a picture changes, and their results are committed under `admin/web/`.
- A script that wants a package does the work with the standard library, or its result is committed and the build reads the committed file.
