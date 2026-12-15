CC = i686-w64-mingw32-gcc
CFLAGS = -O2 -Wall -Wextra -Wno-cast-function-type -static-libgcc
build/ddraw.dll: src/pad.c src/ddraw.def
	mkdir -p build
	$(CC) $(CFLAGS) -shared -o $@ src/pad.c src/ddraw.def -Wl,--kill-at -s
clean:
	rm -rf build
