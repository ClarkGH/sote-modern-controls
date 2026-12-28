CROSS ?= i686-w64-mingw32-gcc
CC ?= gcc
CFLAGS = -O2 -Wall -Wextra -std=c11

.PHONY: all test clean

all: build/dinput.dll

# --kill-at drops the @16 stdcall suffix so the export is plain DirectInputCreateA, like the real DLL.
build/dinput.dll: src/proxy.c src/util.c src/util.h
	$(CROSS) $(CFLAGS) -shared -o $@ src/proxy.c src/util.c -static-libgcc -Wl,--kill-at

test: build/test_util
	./build/test_util

build/test_util: tests/test_util.c src/util.c src/util.h
	$(CC) $(CFLAGS) -o $@ tests/test_util.c src/util.c -lm

clean:
	rm -f build/dinput.dll build/test_util
