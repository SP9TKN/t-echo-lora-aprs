# Renders every screen and menu of the firmware into PNG files, using the real
# display code from src/ (see render_screens.c). Needs a host C compiler and zlib.
#
#   make
#   mkdir -p out/raw && ./render_screens out

VERSION := $(shell git describe --tags --always)

CFLAGS += -O2 -Wall -I. -I../../src -DVERSION=\"$(VERSION)\"
LIBS   += -lz -lm

SRCS := render_screens.c fb_display.c fakes.c \
	../../src/display.c ../../src/menusystem.c ../../src/aprs.c \
	../../src/utils.c ../../src/fasttrigon.c ../../src/wall_clock.c \
	../../src/wx_calib.c ../../src/messages.c ../../src/stations.c \
	../../src/beacon.c

render_screens: $(SRCS)
	$(CC) -o $@ $(CFLAGS) $^ $(LIBS)

clean:
	rm -f render_screens render_screens.exe
