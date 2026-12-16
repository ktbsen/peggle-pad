CC = i686-w64-mingw32-gcc
CFLAGS = -O2 -Wall -Wextra -static-libgcc
build/wsock32.dll: src/pad.c src/present.c src/wsock32.def src/version.rc src/version.h
	mkdir -p build
	i686-w64-mingw32-windres -I src src/version.rc -o build/version.o
	$(CC) $(CFLAGS) -shared -o $@ src/pad.c build/version.o src/wsock32.def -lgdi32 -ladvapi32 -ldxguid -luuid -s
clean:
	rm -rf build

VERSION = $(shell sed -n 's/.*PP_VERSION "\(.*\)"/\1/p' src/version.h)

# Release zip: the DLL from dist/ with the installers, README and LICENSE at the top level.
release: dist/wsock32.dll install.cmd install.ps1 install.sh README.md LICENSE
	rm -rf build/release && mkdir -p build/release/peggle-pad-$(VERSION)
	cp dist/wsock32.dll install.cmd install.ps1 install.sh README.md LICENSE build/release/peggle-pad-$(VERSION)/
	chmod +x build/release/peggle-pad-$(VERSION)/install.sh
	cd build/release && zip -qr ../peggle-pad-$(VERSION).zip peggle-pad-$(VERSION)
	@echo built build/peggle-pad-$(VERSION).zip
