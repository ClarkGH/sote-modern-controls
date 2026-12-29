CROSS ?= i686-w64-mingw32-gcc
CC ?= gcc
CFLAGS = -O2 -Wall -Wextra -std=c11
VERSION ?= 0.1.0
ZIP = build/sote-modern-controls-$(VERSION).zip

.PHONY: all test clean dist

all: build/dinput.dll

# --kill-at drops the @16 stdcall suffix so the export is plain DirectInputCreateA, like the real DLL.
build/dinput.dll: src/proxy.c src/util.c src/util.h
	$(CROSS) $(CFLAGS) -shared -o $@ src/proxy.c src/util.c -static-libgcc -Wl,--kill-at

test: build/test_util
	./build/test_util

build/test_util: tests/test_util.c src/util.c src/util.h
	$(CC) $(CFLAGS) -o $@ tests/test_util.c src/util.c -lm

# -j keeps the zip flat so everything unzips straight into Sdata/.
dist: test build/dinput.dll
	rm -f $(ZIP)
	zip -j $(ZIP) build/dinput.dll sote-modern-controls.ini README.md LICENSE

clean:
	rm -f build/dinput.dll build/test_util build/sote-modern-controls-*.zip
