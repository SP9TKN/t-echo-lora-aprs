/*
 * vim: noexpandtab
 *
 * Copyright (c) 2026 SP9TKN
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 *
 * Host test of src/tracklog.c (track log in flash, a page per track). The
 * flash is simulated in RAM: a write may only turn erased bytes (0xFF) into
 * data, an erase sets one page to 0xFF. The positions are made up.
 */

#include <stdio.h>
#include <string.h>
#include <math.h>

#include "tracklog.h"

static int fails = 0, checks = 0;
#define CHECK(c, ...) do { checks++; if(!(c)) { fails++; printf("FAIL  "); } else { printf("OK    "); } printf(__VA_ARGS__); printf("\n"); } while(0)

// ---------------------------------------------------------------- simulated flash
static uint8_t flash[TRACKLOG_SIZE];
static int writes, erases, overwrites, erase_count[TRACKLOG_PAGES];
static int cut_next_write = -1;   // power loss: only this many bytes of the next write reach the flash, no completion
static int fail_next_write = 0;   // 1: the next write fails without writing, 2: fails after half of it
static int fail_next_erase = 0;
static int erase_budget = -1;     // power loss: only this many erases complete, then the T-Echo is "off"
static bool pending, pending_ok, off;

static ret_code_t fl_write(uint32_t off_, const void *data, uint32_t len)
{
	const uint8_t *d = data;
	if(off || off_ + len > TRACKLOG_SIZE || (off_ % 4) || (len % 4)) {
		overwrites++;
		return NRF_ERROR_INVALID_ADDR;
	}

	uint32_t n = len;
	if(cut_next_write >= 0) {
		n = (uint32_t)cut_next_write;
	} else if(fail_next_write == 1) {
		n = 0;
	} else if(fail_next_write == 2) {
		n = len / 2;
	}

	for(uint32_t i = 0; i < n; i++) {
		if(flash[off_ + i] != 0xFF && flash[off_ + i] != d[i]) {
			overwrites++; // writing over data: a logic error
		}
		flash[off_ + i] &= d[i];
	}
	writes++;

	if(cut_next_write >= 0) {
		cut_next_write = -1;
		off = true; // until reboot()
		return NRF_SUCCESS;
	}

	pending = true;
	pending_ok = (fail_next_write == 0);
	fail_next_write = 0;
	return NRF_SUCCESS;
}

static ret_code_t fl_erase(uint8_t page)
{
	if(off || page >= TRACKLOG_PAGES) {
		return NRF_ERROR_INVALID_ADDR;
	}
	if(erase_budget == 0) {
		off = true;
		return NRF_SUCCESS;
	}
	if(erase_budget > 0) {
		erase_budget--;
	}
	if(fail_next_erase) {
		fail_next_erase--;
		pending = true;
		pending_ok = false;
		return NRF_SUCCESS;
	}
	memset(flash + (uint32_t)page * TRACKLOG_PAGE_SIZE, 0xFF, TRACKLOG_PAGE_SIZE);
	erases++;
	erase_count[page]++;
	pending = true;
	pending_ok = true;
	return NRF_SUCCESS;
}

static const tracklog_flash_t F = { flash, fl_write, fl_erase };

/* Main loop until nothing is left to do. */
static void run(void)
{
	for(int i = 0; i < 100000 && !off; i++) {
		tracklog_process();
		if(pending) {
			pending = false;
			tracklog_done(pending_ok);
		} else if(tracklog_idle()) {
			return;
		}
	}
}

static void reboot(void)
{
	pending = false;
	off = false;
	erase_budget = -1;
	tracklog_init(&F);
}

// ---------------------------------------------------------------- helpers
static uint32_t now = 1764950000;
static double lat = 50.0617, lon = 19.9373; // made up: Krakow, Main Market Square

static void fix(bool valid)
{
	tracklog_fix_t f = { valid, now, (float)lat, (float)lon, 260.4f };
	tracklog_fix(&f);
}

/* Move north for `secs` seconds at `speed` m/s, one fix per second. */
static void ride(int secs, double speed)
{
	for(int i = 0; i < secs; i++) {
		now++;
		lat += speed / 111195.0;
		fix(true);
		run();
	}
}

static uint32_t g32(const uint8_t *s) { return (uint32_t)s[0] | ((uint32_t)s[1] << 8) | ((uint32_t)s[2] << 16) | ((uint32_t)s[3] << 24); }
static uint16_t g16(const uint8_t *s) { return (uint16_t)(s[0] | (s[1] << 8)); }

static uint8_t crc8(const uint8_t *p, int n)
{
	uint8_t crc = 0;
	while(n--) {
		crc ^= *p++;
		for(int k = 0; k < 8; k++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
	}
	return crc;
}

typedef struct { int records, marks_start, marks_stop, points, bad, new_track, new_seg; uint32_t last_time; bool ordered; uint8_t first_flags; } scan_t;

/* Read one track as the web configurator does (chunks of 14 records). */
static scan_t read_track(uint32_t id, uint8_t *last_point)
{
	scan_t sc = {0};
	sc.ordered = true;
	uint8_t buf[14 * TRACKLOG_REC_LEN];
	uint32_t prev = 0;

	for(uint32_t idx = 0; ; ) {
		int n = tracklog_read(id, idx, buf, 14);
		if(n <= 0) {
			if(n < 0) sc.records = -1;
			break;
		}
		for(int k = 0; k < n; k++) {
			const uint8_t *r = buf + k * TRACKLOG_REC_LEN;
			if(sc.records == 0) sc.first_flags = r[14];
			sc.records++;
			if(crc8(r, 15) != r[15]) { sc.bad++; continue; }
			if(r[14] & TRACKLOG_FLAG_MARK) {
				if((r[14] & 3) == TRACKLOG_MARK_START) sc.marks_start++;
				if((r[14] & 3) == TRACKLOG_MARK_STOP) sc.marks_stop++;
			} else {
				sc.points++;
				if(r[14] & TRACKLOG_FLAG_NEW_TRACK) sc.new_track++;
				if(r[14] & TRACKLOG_FLAG_NEW_SEGMENT) sc.new_seg++;
				if(g32(r) < prev) sc.ordered = false;
				prev = g32(r);
				sc.last_time = g32(r);
				if(last_point) memcpy(last_point, r, TRACKLOG_REC_LEN);
			}
		}
		idx += (uint32_t)n;
	}
	return sc;
}

static tracklog_track_t info(uint8_t i)
{
	tracklog_track_t t;
	memset(&t, 0, sizeof(t));
	tracklog_track_info(i, &t);
	return t;
}

static tracklog_track_t newest(void)
{
	return info((uint8_t)(tracklog_track_count() - 1));
}

static int pages_in_use(void)
{
	uint8_t st[TRACKLOG_STATUS_LEN];
	tracklog_status(st, true);
	return g16(st + 4);
}

int main(void)
{
	uint8_t st[TRACKLOG_STATUS_LEN];
	uint8_t rec[TRACKLOG_REC_LEN];

	// ---- an area with garbage of other firmware: pages are erased when they are needed
	memset(flash, 0x5A, sizeof(flash));
	reboot();
	tracklog_status(st, true);
	CHECK(tracklog_track_count() == 0 && !tracklog_is_recording() && !tracklog_is_full() && (st[0] & TRACKLOG_ST_READY),
			"garbage area: no tracks, room for recordings");
	CHECK(tracklog_used_percent() == 0 && g16(st + 6) == TRACKLOG_PAGES, "0 %% used, %u pages", g16(st + 6));

	CHECK(tracklog_start(now) == NRF_SUCCESS && tracklog_is_recording() && tracklog_track_count() == 1, "start: track 1, recording");
	run();
	CHECK(erases == 1 && pages_in_use() == 1 && overwrites == 0, "one garbage page erased for it, nothing else touched");
	tracklog_track_t t1 = newest();
	CHECK(t1.id == 1 && t1.recording && t1.points == 0 && t1.t0 == now, "track 1: start time, no points yet");

	// ---- points: every 2 s while moving, nothing while standing
	ride(60, 5.0);
	scan_t sc = read_track(1, rec);
	CHECK(sc.points == 30 && sc.first_flags == (TRACKLOG_FLAG_MARK | TRACKLOG_MARK_START), "60 s riding: 30 points after the start marker (%d)", sc.points);
	CHECK(sc.new_track == 1 && sc.new_seg == 0, "first point starts the track");
	int before = sc.points;
	ride(120, 0.0);
	sc = read_track(1, NULL);
	CHECK(sc.points == before + 1, "standing: one point (the last metres of the ride), then none (%d)", sc.points - before);
	before = sc.points;
	ride(20, 1.0);
	sc = read_track(1, NULL);
	CHECK(sc.points - before >= 4 && sc.points - before <= 5, "walking 20 s at 1 m/s: a point every 4 m (%d)", sc.points - before);

	now += 10; lat += 20.0 / 111195.0; lon += 0.0001234;
	fix(true); run();
	read_track(1, rec);
	int32_t la = (int32_t)g32(rec + 4), lo = (int32_t)g32(rec + 8);
	int16_t al = (int16_t)g16(rec + 12);
	CHECK(fabs(la / 1e7 - lat) < 4e-6 && fabs(lo / 1e7 - lon) < 4e-6 && al == 260 && g32(rec) == now, "point: %.7f %.7f %d m, time of the fix", la / 1e7, lo / 1e7, al);
	t1 = newest();
	CHECK(t1.points == (uint32_t)read_track(1, NULL).points && t1.dist_m > 300 && t1.dist_m < 340 && t1.t1 == now,
			"track info: %u points, %u m, last time", t1.points, t1.dist_m);

	// ---- no fix for 2 minutes: the next point starts a new segment
	for(int i = 0; i < 120; i++) { now++; fix(false); run(); }
	ride(10, 5.0);
	CHECK(read_track(1, NULL).new_seg == 1, "after 2 min without a fix: new segment");

	// ---- a reset during the recording: it continues, with a new segment
	before = read_track(1, NULL).points;
	reboot();
	CHECK(tracklog_is_recording() && tracklog_track_count() == 1 && newest().points == (uint32_t)before, "reset: recording continues, track info restored");
	ride(10, 5.0);
	sc = read_track(1, NULL);
	CHECK(sc.points == before + 5 && sc.new_seg == 2 && sc.new_track == 1, "after the reset: points again, new segment");
	CHECK(abs((int)newest().dist_m - (int)(t1.dist_m + 50 + 25)) <= 30, "distance continues after the reset: %u m", newest().dist_m);

	// ---- stop
	tracklog_stop(now); run();
	ride(10, 5.0);
	sc = read_track(1, NULL);
	CHECK(!tracklog_is_recording() && sc.marks_stop == 1 && sc.points == before + 5, "stop: marker, no more points");
	reboot();
	CHECK(!tracklog_is_recording() && newest().points == (uint32_t)sc.points, "after a reset: stays stopped");

	// ---- a long second track over several pages; every track starts on a page of its own
	tracklog_start(now); run();
	ride(1300, 6.0); // 650 points: 3 pages
	tracklog_stop(now); run();
	sc = read_track(2, NULL);
	CHECK(tracklog_track_count() == 2 && newest().id == 2 && sc.records == 652 && sc.points == 650 && sc.ordered && sc.marks_start == 1 && sc.marks_stop == 1,
			"track 2: 650 points over its pages, in order (%d records)", sc.records);
	CHECK(newest().pages == 3 && pages_in_use() == 4, "track 2 has 3 pages, 4 pages in use (%d)", pages_in_use());
	CHECK(fabs(newest().dist_m - 649 * 12.0) < 20, "track 2 distance %u m", newest().dist_m);

	// ---- a third, short track
	tracklog_start(now); run();
	ride(40, 5.0);
	tracklog_stop(now); run();
	CHECK(tracklog_track_count() == 3 && read_track(3, NULL).points == 20, "track 3: 20 points");

	// ---- delete the track in the middle: its pages are erased, the others stay
	int e0 = erases;
	CHECK(tracklog_delete_track(2) == NRF_SUCCESS && tracklog_track_count() == 2 && info(0).id == 1 && info(1).id == 3, "delete track 2: tracks 1 and 3 left");
	CHECK(tracklog_read(2, 0, rec, 1) < 0, "track 2 cannot be read any more");
	run();
	CHECK(erases - e0 == 3 && pages_in_use() == 2, "its 3 pages erased, 2 pages in use");
	CHECK(tracklog_delete_track(2) == NRF_ERROR_NOT_FOUND, "deleting it again: not found");
	reboot();
	CHECK(tracklog_track_count() == 2 && read_track(1, NULL).points == before + 5 && read_track(3, NULL).points == 20, "after a reset: tracks 1 and 3 unchanged");

	// ---- the next track takes free pages, also the ones of track 2
	tracklog_start(now); run();
	CHECK(newest().id == 4, "new track gets a new id (4)");
	ride(600, 6.0);
	tracklog_stop(now); run();
	CHECK(read_track(4, NULL).points == 300 && overwrites == 0, "track 4: 300 points, never wrote over data");

	// ---- a reset while a track is deleted: the rest of it goes at the next start
	e0 = erases;
	tracklog_delete_track(4);
	erase_budget = 1; // its first page is erased, then the power goes
	run();
	reboot();
	CHECK(tracklog_track_count() == 2 && tracklog_read(4, 0, rec, 1) < 0, "reset during delete: track 4 stays deleted");
	run();
	CHECK(pages_in_use() == 2 && erases - e0 == 2, "its other page erased at the next start (%d erases)", erases - e0);

	// ---- power loss while a point is written: the cut record is skipped, nothing after it is lost
	tracklog_start(now); run();
	ride(4, 5.0);
	cut_next_write = 6;
	now += 2; lat += 10.0 / 111195.0; fix(true);
	tracklog_process(); // the write starts, the T-Echo loses power
	reboot();
	CHECK(tracklog_is_recording(), "power loss: recording continues");
	ride(10, 5.0);
	uint32_t id5 = newest().id;
	sc = read_track(id5, NULL);
	CHECK(sc.bad == 1 && overwrites == 0, "the cut record fails its check, no write over it");

	// ---- a write that fails: retried, no hole in the log
	int pts = sc.points;
	fail_next_write = 1;
	ride(4, 5.0);
	sc = read_track(id5, NULL);
	CHECK(sc.points == pts + 2 && sc.bad == 1, "failed write (nothing written): retried in the same place");
	fail_next_write = 2;
	ride(4, 5.0);
	sc = read_track(id5, NULL);
	CHECK(sc.points == pts + 4 && sc.bad == 2, "failed write (half written): skipped, retried in the next slot");
	reboot();
	ride(4, 5.0);
	CHECK(read_track(id5, NULL).points == pts + 6 && overwrites == 0, "after a reset: everything readable, never wrote over data");

	// ---- delete the recording track: the recording ends
	CHECK(tracklog_delete_track(id5) == NRF_SUCCESS && !tracklog_is_recording() && tracklog_track_count() == 2, "deleting the recording track ends the recording");
	ride(4, 5.0);
	run();
	CHECK(pages_in_use() == 2, "its page freed");

	// ---- full: the recording stops, the stop marker is the last record
	tracklog_start(now); run();
	for(int i = 0; i < 40000 && tracklog_is_recording(); i++) {
		now += 2;
		lat += 10.0 / 111195.0;
		fix(true);
		run();
	}
	tracklog_status(st, true);
	CHECK(!tracklog_is_recording() && tracklog_is_full() && (st[0] & TRACKLOG_ST_FULL) && pages_in_use() == TRACKLOG_PAGES, "full: recording ended, all pages in use");
	CHECK(tracklog_used_percent() == 100, "100 %% used");
	sc = read_track(newest().id, NULL);
	CHECK(sc.marks_stop == 1 && sc.records == (TRACKLOG_PAGES - 2) * TRACKLOG_PAGE_RECS, "the last record is its stop marker (%d records)", sc.records);
	CHECK(tracklog_start(now) == NRF_ERROR_NO_MEM && !tracklog_is_recording(), "start with a full log: refused");
	CHECK(overwrites == 0, "full log: never wrote over data");

	// ---- wear: every page was erased about as often
	int emin = 1000, emax = 0;
	for(int p = 0; p < TRACKLOG_PAGES; p++) { if(erase_count[p] < emin) emin = erase_count[p]; if(erase_count[p] > emax) emax = erase_count[p]; }
	CHECK(emax - emin <= 3, "erases spread over the pages: %d..%d (the pages of the kept tracks least)", emin, emax);

	// ---- delete one track frees its pages, then all
	uint32_t big = newest().id;
	tracklog_delete_track(big); run();
	CHECK(!tracklog_is_full() && pages_in_use() == 2, "deleting the big track frees its pages");
	tracklog_delete();
	CHECK(tracklog_track_count() == 0 && (tracklog_status(st, true), (st[0] & TRACKLOG_ST_DELETING)), "delete all: no tracks, erasing");
	run();
	CHECK(pages_in_use() == 0 && tracklog_idle(), "all pages erased");
	reboot();
	CHECK(tracklog_track_count() == 0, "after a reset: still empty");
	tracklog_start(now); run();
	ride(10, 5.0);
	CHECK(tracklog_track_count() == 1 && read_track(newest().id, NULL).points == 5, "new recording after delete all");

	// ---- delete all while recording, then start right away (the erases are still running)
	tracklog_delete();
	CHECK(!tracklog_is_recording(), "delete all ends the recording");
	CHECK(tracklog_start(now) == NRF_SUCCESS, "start during the erase");
	run();
	ride(6, 5.0);
	CHECK(tracklog_track_count() == 1 && read_track(newest().id, NULL).points == 3 && overwrites == 0, "the new track is recorded");

	// ---- an erase fails once: tried again
	tracklog_stop(now); run();
	fail_next_erase = 1;
	tracklog_delete_track(newest().id);
	run();
	CHECK(pages_in_use() == 0 && tracklog_idle(), "failed erase: tried again");

	// ---- the clock is not set: no point (the time would be wrong)
	tracklog_start(now); run();
	uint32_t keep = now;
	now = 0;
	for(int i = 0; i < 10; i++) { lat += 10.0 / 111195.0; fix(true); run(); }
	now = keep;
	CHECK(newest().points == 0, "no time from the GNSS yet: no points");

	// ---- the Bluetooth list entry
	uint8_t b[TRACKLOG_INFO_LEN];
	CHECK(tracklog_track_info_bytes(0, b) && g32(b) == newest().id && b[22] == 1 && !tracklog_track_info_bytes(1, b), "list entry: id, recording flag; none past the end");

	printf("\n%d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
