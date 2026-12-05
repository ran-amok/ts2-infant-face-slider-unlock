# Two 32-bit Windows DLLs (ASI plugins), cross-built with mingw-w64, each
# from ONE self-contained source file:
#
#     out/infantface-game.asi      src/infantface-game.c      for the game
#     out/infantface-bodyshop.asi  src/infantface-bodyshop.c  for Body Shop
#
# `make` on any Linux box with i686-w64-mingw32-gcc; the GitHub Actions
# workflow in .github/workflows/release.yml runs exactly this, and the
# released .asi files are the files that run produced.
#
# THE BUILD IS REPRODUCIBLE: no timestamp goes into the PE header
# (--no-insert-timestamp), no path or date into the code, so the same source
# built by the same toolchain gives the same bytes.  To check a release
# yourself, build its tag with the toolchain the workflow uses (Ubuntu 24.04's
# gcc-mingw-w64-i686; the run's log prints the exact package versions) and
# compare sha256 with the release's SHA256SUMS:
#
#     git clone <this repository> && cd <it> && git checkout v1.0.0
#     make && sha256sum out/*.asi
#
# The one input besides the source is the build id below, which is compiled
# into each .asi and printed on the first line of its log.  It comes from git;
# building from a source archive (no .git), pass it: `make BUILD_ID=v1.0.0`.
#
# Do not rename the outputs. GNU ld derives a DLL's default ImageBase from a
# hash of the output FILENAME, so building to a different name shifts the base
# and every relocation with it: a different sha256 for identical code.
CC      := i686-w64-mingw32-gcc
CFLAGS  := -m32 -O2 -Wall -Wextra -std=gnu99 -fno-strict-aliasing
LDFLAGS := -shared -static-libgcc -Wl,--enable-stdcall-fixup -s
LIBS    := -luser32 -lkernel32

# The tag or commit, +dirty for an uncommitted tree.
BUILD_ID := $(shell git describe --tags --always --dirty 2>/dev/null || echo unknown)

ASI := out/infantface-game.asi out/infantface-bodyshop.asi

all: $(ASI)

# The id is an input like the source is: out/build-id changes when it does,
# so a new commit or tag rebuilds them instead of leaving the old id in.
out/build-id: FORCE | out
	@echo '$(BUILD_ID)' | cmp -s - $@ || echo '$(BUILD_ID)' > $@

out/infantface-%.asi: src/infantface-%.c out/build-id | out
	$(CC) $(CFLAGS) -DINFANTFACE_BUILD='"$(BUILD_ID)"' $(LDFLAGS) -Wl,--no-insert-timestamp \
	    -o $@ $< $(LIBS)

out:
	mkdir -p out

clean:
	rm -rf out

FORCE:

.PHONY: all clean FORCE
