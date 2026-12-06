# Host tests: the pure-logic modules of the firmware compiled for the PC,
# checked against independent references.
#
#   make            build and run all tests
#   make clean
#
# Needs a C compiler, Python 3 with time zone data (Linux: built in;
# Windows: pip install tzdata) and Node.js (for the web configurator math).
#
#   test_messages    src/messages.c, src/stations.c: APRS messages (send, ack,
#                    retries, receive, saving/restoring), heard stations, rings
#   test_msglog      src/msglog.c: message log in flash (simulated): restart,
#                    ring of pages, power loss, damaged pages, old record
#   test_wx_calib    src/wx_calib.c: BME280 correction table and heating model,
#                    checked by check_wx_calib.py; the same vectors check the
#                    calibration math of docs/index.html (check_page_math.js)
#   test_wall_clock  src/wall_clock.c: time zones and EU daylight saving time,
#                    checked by check_wall_clock.py against the IANA database
#   test_beacon      src/beacon.c: when the tracker sends a position report
#                    (standard rules, SmartBeaconing, fixed interval, setting)
#   test_tracklog    src/tracklog.c: track log in flash (simulated): points,
#                    segments, reset, power loss, failed writes, full, delete
#
# Copyright (c) 2026 SP9TKN, MIT license (see COPYING).

ifeq ($(origin CC),default)
CC     := gcc
endif
PYTHON ?= python3
NODE   ?= node
OUT    := out

# the SDK stubs (sdk_errors.h, nrf_error.h) are shared with the screen renderer
CFLAGS += -O1 -g -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -D__USE_MINGW_ANSI_STDIO=1 -I../screens -I../../src

.PHONY: all test clean

all: test

$(OUT):
	mkdir -p $(OUT)

$(OUT)/test_messages: test_messages.c ../../src/messages.c ../../src/stations.c | $(OUT)
	$(CC) $(CFLAGS) -o $@ $^

$(OUT)/test_msglog: test_msglog.c ../../src/msglog.c ../../src/messages.c | $(OUT)
	$(CC) $(CFLAGS) -DMSGLOG_HOST_TEST -o $@ $^

$(OUT)/test_wx_calib: test_wx_calib.c ../../src/wx_calib.c | $(OUT)
	$(CC) $(CFLAGS) -DWX_CALIB_HOST_TEST -o $@ $^ -lm

$(OUT)/test_wall_clock: test_wall_clock.c ../../src/wall_clock.c | $(OUT)
	$(CC) $(CFLAGS) -o $@ $^

$(OUT)/test_beacon: test_beacon.c ../../src/beacon.c ../../src/utils.c | $(OUT)
	$(CC) $(CFLAGS) -o $@ $^ -lm

$(OUT)/test_tracklog: test_tracklog.c ../../src/tracklog.c | $(OUT)
	$(CC) $(CFLAGS) -DTRACKLOG_HOST_TEST -o $@ $^ -lm

test: $(OUT)/test_messages $(OUT)/test_msglog $(OUT)/test_wx_calib $(OUT)/test_wall_clock $(OUT)/test_beacon $(OUT)/test_tracklog
	$(OUT)/test_messages
	$(OUT)/test_msglog
	$(OUT)/test_wx_calib > $(OUT)/wx_calib.jsonl
	$(PYTHON) check_wx_calib.py $(OUT)/wx_calib.jsonl $(OUT)/wx_calib_vectors.json
	$(NODE) check_page_math.js ../../docs/index.html $(OUT)/wx_calib_vectors.json
	$(OUT)/test_wall_clock > $(OUT)/wall_clock.txt
	$(PYTHON) check_wall_clock.py $(OUT)/wall_clock.txt
	$(OUT)/test_beacon
	$(OUT)/test_tracklog

clean:
	rm -rf $(OUT)
