CC = i686-w64-mingw32-gcc
CFLAGS = -O2 -Wall -Wextra -static-libgcc
build/wsock32.dll: src/pad.c src/wsock32.def
	mkdir -p build
	$(CC) $(CFLAGS) -shared -o $@ src/pad.c src/wsock32.def -lgdi32 -s
clean:
	rm -rf build
