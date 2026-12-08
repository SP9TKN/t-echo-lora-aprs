/*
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
 * Host test of src/messages.c (APRS messages, saving/restoring) and
 * src/stations.c (heard stations, Circles rings). The radio is replaced by a
 * recorder. Callsigns are made up (N0CALL...N9CALL).
 */

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <nrf_error.h>
#include "messages.h"
#include "stations.h"

static int fails = 0, checks = 0;
#define CHECK(c, ...) do { checks++; if(!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while(0)

static char own[16] = "N0CALL-7";
static ret_code_t tx_result = NRF_SUCCESS;
static char last_tx[128];
static int tx_count = 0;
static bool clock_valid = true;

static void io_own(char *buf, size_t len) { snprintf(buf, len, "%s", own); }
static ret_code_t io_tx(const char *to, const char *text, const char *no)
{
	if(tx_result != NRF_SUCCESS) return tx_result;
	snprintf(last_tx, sizeof(last_tx), ":%-9s:%s%s%s", to, text, no[0] ? "{" : "", no);
	tx_count++;
	return NRF_SUCCESS;
}
static bool io_time(uint32_t *t) { *t = 1796000000u; return clock_valid; }
static const messages_io_t io = { io_own, io_tx, io_time };

static bool rx(const char *tnc2, uint64_t now)   // "SRC>DEST,PATH::ADDRESSEE:text"
{
	uint8_t f[300];
	f[0] = '<'; f[1] = 0xFF; f[2] = 0x01;
	size_t n = strlen(tnc2);
	memcpy(f + 3, tnc2, n);
	return messages_on_rx(f, n + 3, now);
}

static void test_send_receive(void)
{
	messages_init(&io, 41);  // first number 42
	uint32_t seq;

	// --- sending ---
	CHECK(messages_send("N1CALL-9", "Hello from the T-Echo", 1000, &seq) == NRF_SUCCESS, "send ok");
	CHECK(messages_count() == 1 && messages_get(0)->state == MESSAGES_STATE_PENDING && strcmp(messages_get(0)->msgno, "42") == 0, "pending, msgno 42: %s", messages_get(0)->msgno);
	CHECK(messages_loop(1000) && tx_count == 1, "first transmission at once");
	CHECK(strcmp(last_tx, ":N1CALL-9 :Hello from the T-Echo{42") == 0, "frame: %s", last_tx);
	CHECK(!messages_loop(20000) && tx_count == 1, "no retry before 30 s");
	CHECK(messages_loop(31000) && tx_count == 2 && messages_get(0)->tries == 2, "retry after 30 s");
	tx_result = NRF_ERROR_BUSY;
	CHECK(!messages_loop(91001) && tx_count == 2 && messages_get(0)->tries == 2, "busy radio: wait");
	tx_result = NRF_SUCCESS;
	CHECK(messages_loop(91002) && tx_count == 3, "retry when free");
	// ack from the addressee (via a digipeater path, lower case "ack")
	uint32_t ch = messages_change_count();
	CHECK(!rx("N1CALL-9>APLRT1,WIDE1-1::N0CALL-7 :ack42", 95000), "ack is not a new message");
	CHECK(messages_get(0)->state == MESSAGES_STATE_ACKED && messages_change_count() != ch, "state acked");
	CHECK(!messages_tx_pending(), "nothing pending");
	CHECK(!messages_loop(500000) && tx_count == 3, "no more transmissions after ack");

	// no ack at all: 4 transmissions, then NO_ACK
	CHECK(messages_send("N2CALL", "anybody?", 600000, &seq) == NRF_SUCCESS, "second message");
	CHECK(strcmp(messages_get(0)->msgno, "43") == 0, "msgno 43: %s", messages_get(0)->msgno);
	uint64_t t = 600000;
	for(int i = 0; i < 4; i++) { messages_loop(t); t += 130000; }
	CHECK(messages_get(0)->tries == 4 && messages_get(0)->state == MESSAGES_STATE_PENDING, "4 tries, waiting for the last ack");
	messages_loop(t);
	CHECK(messages_get(0)->state == MESSAGES_STATE_NO_ACK, "no ack after the last wait: %u", messages_get(0)->state);

	// rejection
	messages_send("N3CALL", "rej me", 2000000, &seq);
	messages_loop(2000000);
	rx("N3CALL>APRS::N0CALL-7 :rej44", 2001000);
	CHECK(messages_get(0)->state == MESSAGES_STATE_REJECTED, "rejected");
	// an ack from a different station does not count
	messages_send("N4CALL", "x", 2100000, &seq);
	messages_loop(2100000);
	rx("N5CALL>APRS::N0CALL-7 :ack45", 2101000);
	CHECK(messages_get(0)->state == MESSAGES_STATE_PENDING, "ack from another call ignored");
	rx("N4CALL>APRS::N0CALL-7 :ack45", 2102000);
	CHECK(messages_get(0)->state == MESSAGES_STATE_ACKED && !messages_tx_pending(), "acked by the right call");

	// --- receiving ---
	tx_count = 0;
	CHECK(rx("N6CALL-10>APLRT1,WIDE1-1::N0CALL-7 :Hello, test 73{A1}", 3000000), "incoming message");
	const message_t *in = messages_get(0);
	CHECK(in->dir == MESSAGES_DIR_IN && strcmp(in->peer, "N6CALL-10") == 0 && strcmp(in->text, "Hello, test 73") == 0 && strcmp(in->msgno, "A1") == 0,
			"parsed: %s / %s / %s", in->peer, in->text, in->msgno);
	CHECK(in->time_valid && in->time == 1796000000u, "unix time stored");
	CHECK(!messages_loop(3000500) && tx_count == 0, "ack waits 1.5 s");
	messages_loop(3001600);
	CHECK(tx_count == 1 && strcmp(last_tx, ":N6CALL-10:ackA1") == 0, "ack sent: %s", last_tx);
	// copy via a digipeater 3 s later: no new message, no second ack
	CHECK(!rx("N6CALL-10>APLRT1,N0CALL-2*::N0CALL-7 :Hello, test 73{A1}", 3003000), "copy ignored");
	messages_loop(3010000);
	CHECK(tx_count == 1 && messages_count() == 5, "no second ack, count %u", messages_count());
	// retry of the sender after 60 s: ack again
	rx("N6CALL-10>APLRT1::N0CALL-7 :Hello, test 73{A1}", 3061600);
	messages_loop(3063200);
	CHECK(tx_count == 2, "re-ack of a retry");
	// message to someone else, call without SSID, own message heard back, position, bulletin, garbage
	CHECK(!rx("N6CALL-10>APRS::N0CALL-8 :not for us{5", 3100000), "other addressee");
	CHECK(!rx("N6CALL-10>APRS::N0CALL   :no SSID{6", 3100000), "call without SSID is another station");
	CHECK(!rx("N0CALL-7>APRS::N0CALL-7 :me to me{7", 3100000), "own message");
	CHECK(!rx("N6CALL-10>APRS:!4903.50N/07201.75W>test", 3100000), "position report");
	CHECK(!rx("N6CALL-10>APRS::BLN1     :bulletin", 3100000), "bulletin");
	CHECK(!rx("garbage", 3100000), "garbage");
	// message without number: stored, no ack
	tx_count = 0;
	CHECK(rx("N7CALL>APRS::n0call-7 :no number here\r\n", 3200000), "lower-case addressee, no number");
	CHECK(strcmp(messages_get(0)->text, "no number here") == 0 && messages_get(0)->msgno[0] == 0, "text trimmed: '%s'", messages_get(0)->text);
	messages_loop(3300000);
	CHECK(tx_count == 0, "no ack without number");
	// own callsign not set: nothing works
	strcpy(own, "");
	CHECK(messages_send("N1CALL", "x", 4000000, &seq) == NRF_ERROR_INVALID_STATE, "no own call");
	CHECK(!rx("N7CALL>APRS::N0CALL-7 :x{9", 4000000), "no own call: nothing received");
	strcpy(own, "N0CALL-7");

	// validation
	CHECK(messages_send("n1call", "x", 5000000, &seq) == NRF_ERROR_INVALID_PARAM, "lower case addressee rejected");
	CHECK(messages_send("N1CALLABCD", "x", 5000000, &seq) == NRF_ERROR_INVALID_PARAM, "addressee too long");
	CHECK(messages_send("N1CALL", "", 5000000, &seq) == NRF_ERROR_INVALID_DATA, "empty text");
	CHECK(messages_send("N1CALL", "a{b", 5000000, &seq) == NRF_ERROR_INVALID_DATA, "brace in text");
	char longtxt[80]; memset(longtxt, 'x', 68); longtxt[68] = 0;
	CHECK(messages_send("N1CALL", longtxt, 5000000, &seq) == NRF_ERROR_INVALID_DATA, "68 chars too long");
	longtxt[67] = 0;
	CHECK(messages_send("N1CALL", longtxt, 5000000, &seq) == NRF_SUCCESS, "67 chars ok");
	// at most 4 pending
	messages_send("N1A", "1", 5000000, &seq); messages_send("N1B", "2", 5000000, &seq); messages_send("N1C", "3", 5000000, &seq);
	CHECK(messages_pending_count() == 4, "4 pending: %u", messages_pending_count());
	CHECK(messages_send("N1D", "4", 5000000, &seq) == NRF_ERROR_NO_MEM, "5th rejected");
	// the store wraps at MESSAGES_STORE, newest first
	for(int i = 0; i < MESSAGES_STORE + 20; i++) {
		char frame[64];
		snprintf(frame, sizeof frame, "N8CALL-%d>APRS::N0CALL-7 :msg %d", i % 5, i);
		rx(frame, 6000000 + (uint64_t)i * 100000);
	}
	char oldest[16];
	snprintf(oldest, sizeof oldest, "msg %d", 20);
	CHECK(messages_count() == MESSAGES_STORE && strcmp(messages_get(0)->text, "msg 119") == 0
			&& strcmp(messages_get(MESSAGES_STORE - 1)->text, oldest) == 0,
			"ring of %d: newest %s, oldest %s", MESSAGES_STORE, messages_get(0)->text, messages_get(MESSAGES_STORE - 1)->text);
	// message number wraps 999 -> 1
	messages_init(&io, 998);
	messages_send("N9CALL", "a", 0, &seq); CHECK(strcmp(messages_get(0)->msgno, "999") == 0, "999");
	messages_send("N9CALL", "b", 0, &seq); CHECK(strcmp(messages_get(0)->msgno, "1") == 0, "wrap to 1: %s", messages_get(0)->msgno);
	// clock not set: seconds since start
	clock_valid = false;
	rx("N9CALL-1>APRS::N0CALL-7 :t", 90000);
	CHECK(!messages_get(0)->time_valid && messages_get(0)->time == 90, "uptime seconds");
	clock_valid = true;
	// the clock becomes valid later (GNSS or the web configurator): the real time is filled in
	uint32_t changes_before = messages_change_count();
	messages_fix_times(1796001000u, 100); // now: 100 s after the start
	CHECK(messages_get(0)->time_valid && messages_get(0)->time == 1796001000u - 10 && messages_change_count() != changes_before,
			"time of reception filled in: %u", messages_get(0)->time);
	CHECK(!messages_get(0)->stored, "message written to the log again with its time");
	messages_fix_times(1796002000u, 1100);
	CHECK(messages_get(0)->time == 1796001000u - 10, "a valid time is not changed again");
}

static void test_save_restore(void)
{
	uint8_t buf[MESSAGES_SAVE_MAX_LEN + 3], buf2[MESSAGES_SAVE_MAX_LEN + 3];
	uint32_t seq;

	// 10 messages: only the newest 8 are saved
	messages_init(&io, 100);
	clock_valid = false;
	rx("N1CALL>APRS::N0CALL-7 :before the clock{X1}", 5000);  // time = 5 s since start
	clock_valid = true;
	for(int i = 0; i < 7; i++) {
		char frame[64];
		snprintf(frame, sizeof frame, "N2CALL-%d>APRS::N0CALL-7 :in %d{%d}", i, i, i);
		rx(frame, 10000 + i * 1000);
	}
	for(int k = 0; k < 20; k++) messages_loop(18000 + k); // send all acks (one per call)
	messages_send("N3CALL", "out acked", 20000, &seq);
	messages_loop(20000);
	rx("N3CALL>APRS::N0CALL-7 :ack101", 21000);
	messages_send("N4CALL-5", "out pending", 30000, &seq);
	messages_loop(30000);
	CHECK(messages_count() == 10 && messages_get(0)->state == MESSAGES_STATE_PENDING, "10 messages, newest pending");

	size_t len = messages_serialize(buf, sizeof(buf));
	CHECK(len > 2 && len <= MESSAGES_SAVE_MAX_LEN && buf[0] == 1 && buf[1] == MESSAGES_SAVED, "serialized %zu bytes, %u messages", len, buf[1]);
	CHECK(messages_serialize(buf2, MESSAGES_SAVE_MAX_LEN - 1) == 0, "too small buffer: nothing");

	// a retry of the pending message does not change the saved data
	messages_loop(30000 + 31000);
	CHECK(messages_get(0)->tries == 2, "retry happened");
	size_t len2 = messages_serialize(buf2, sizeof(buf2));
	CHECK(len2 == len && memcmp(buf, buf2, len) == 0, "retry: same data, no flash write needed");

	// restart: restore
	message_t before[MESSAGES_SAVED];
	for(uint8_t i = 0; i < MESSAGES_SAVED; i++) before[i] = *messages_get(i);
	messages_init(&io, 7);
	CHECK(messages_restore(buf, len), "restore ok");
	CHECK(messages_count() == MESSAGES_SAVED, "8 restored: %u", messages_count());
	bool same = true;
	for(uint8_t i = 0; i < MESSAGES_SAVED; i++) {
		const message_t *m = messages_get(i);
		if(strcmp(m->peer, before[i].peer) || strcmp(m->text, before[i].text) || strcmp(m->msgno, before[i].msgno) || m->dir != before[i].dir) same = false;
	}
	CHECK(same, "same messages in the same order");
	CHECK(messages_get(0)->state == MESSAGES_STATE_NO_ACK && messages_get(0)->tries == MESSAGES_TX_TRIES && !messages_tx_pending(),
			"pending message restored as no ack, not resumed");
	CHECK(messages_get(1)->state == MESSAGES_STATE_ACKED && strcmp(messages_get(1)->text, "out acked") == 0, "acked message kept");
	CHECK(messages_get(2)->time_valid && messages_get(2)->time == 1796000000u, "valid time kept");
	int tx_before = tx_count;
	CHECK(!messages_loop(100000) && tx_count == tx_before, "nothing to transmit after a restore");

	// incoming retry of a restored message: no new entry
	CHECK(!rx("N2CALL-6>APRS::N0CALL-7 :in 6{6}", 200000), "duplicate of a restored message");
	CHECK(messages_count() == MESSAGES_SAVED, "still 8");
	// new message after the restore: numbering continues, the oldest restored one is still there
	CHECK(rx("N5CALL>APRS::N0CALL-7 :after restart", 300000) && messages_count() == 9 && messages_get(0)->seq > messages_get(1)->seq, "new message on top");

	// message without a valid time: restored with an unknown time
	messages_init(&io, 7);
	clock_valid = false;
	rx("N1CALL>APRS::N0CALL-7 :no clock", 5000);
	clock_valid = true;
	len = messages_serialize(buf, sizeof(buf));
	messages_init(&io, 7);
	CHECK(messages_restore(buf, len) && !messages_get(0)->time_valid && messages_get(0)->time == MESSAGES_TIME_UNKNOWN, "unknown time after restart");

	// flash padding: up to 3 extra bytes are fine, more are not
	memset(buf + len, 0xFF, 4);
	messages_init(&io, 7);
	CHECK(messages_restore(buf, len + 3) && messages_count() == 1, "3 bytes padding accepted");
	messages_init(&io, 7);
	CHECK(!messages_restore(buf, len + 4) && messages_count() == 0, "4 extra bytes rejected");

	// largest possible data: 8 messages with all fields at their maximum length
	messages_init(&io, 7);
	char text[MESSAGES_TEXT_MAX + 1];
	memset(text, 'x', MESSAGES_TEXT_MAX); text[MESSAGES_TEXT_MAX] = 0;
	for(int i = 0; i < 9; i++) {
		char frame[160];
		snprintf(frame, sizeof frame, "N6CALL-1%d>APRS::N0CALL-7 :%s{ABCD%d", i % 6, text, i);
		rx(frame, 1000 + i);
	}
	len = messages_serialize(buf, sizeof(buf));
	CHECK(len == MESSAGES_SAVE_MAX_LEN, "maximum size %zu == %d", len, MESSAGES_SAVE_MAX_LEN);
	messages_init(&io, 7);
	CHECK(messages_restore(buf, len) && messages_count() == 8 && strlen(messages_get(0)->text) == MESSAGES_TEXT_MAX, "maximum size restored");

	// invalid data restores nothing
	messages_init(&io, 7);
	rx("N1CALL>APRS::N0CALL-7 :keep me", 1000);
	len = messages_serialize(buf, sizeof(buf));
	memcpy(buf2, buf, len);
	messages_init(&io, 7);
	buf2[0] = 2;
	CHECK(!messages_restore(buf2, len), "unknown version");
	buf2[0] = 1; buf2[1] = MESSAGES_SAVED + 1;
	CHECK(!messages_restore(buf2, len), "too many messages");
	buf2[1] = 2;
	CHECK(!messages_restore(buf2, len), "count larger than the data");
	buf2[1] = 1;
	CHECK(!messages_restore(buf2, len - 1), "truncated");
	buf2[8] = MESSAGES_CALL_MAX + 1;
	CHECK(!messages_restore(buf2, len), "peer too long");
	buf2[8] = buf[8];
	buf2[2] = (uint8_t)(MESSAGES_DIR_IN | (MESSAGES_STATE_ACKED << 4));
	CHECK(!messages_restore(buf2, len), "incoming message with an outgoing state");
	buf2[2] = (uint8_t)(MESSAGES_DIR_OUT | (6 << 4));
	CHECK(!messages_restore(buf2, len), "unknown state");
	CHECK(!messages_restore(buf2, 1), "too short");
	CHECK(messages_count() == 0, "nothing restored from invalid data");
	CHECK(messages_restore(buf, len) && messages_count() == 1, "valid data still fine");
}

static void test_stations(void)
{
	stations_clear();
	stations_update("N1CALL-1", 49.0f, 11.0f, 1000);
	stations_update("N2CALL-2", 49.1f, 11.1f, 2000);
	stations_update("N1CALL-1", 49.2f, 11.2f, 3000);
	CHECK(stations_count() == 2 && strcmp(stations_get(0)->call, "N1CALL-1") == 0 && stations_get(0)->lat == 49.2f && strcmp(stations_get(1)->call, "N2CALL-2") == 0, "update moves to top");
	for(int i = 0; i < 30; i++) { char c[16]; snprintf(c, sizeof c, "T%d", i); stations_update(c, 49.0f, 11.0f, 10000 + i); }
	CHECK(stations_count() == STATIONS_MAX && strcmp(stations_get(0)->call, "T29") == 0 && strcmp(stations_get(STATIONS_MAX - 1)->call, "T6") == 0,
			"full list keeps the newest 24: last %s", stations_get(STATIONS_MAX - 1)->call);
	stations_update("", 1, 1, 1);
	CHECK(stations_count() == STATIONS_MAX, "empty call ignored");

	// heard stations: every frame counts, the position only from position reports
	stations_clear();
	stations_rx_t rx = {"N3CALL-9", true, 50.1f, 19.2f, 300.0f, 1796477000u, -95.0f, 7.25f, '/', 'b',
		"WIDE1-1", "a comment that is much longer than the 28 bytes of the list"};
	stations_heard(&rx, 5000);
	stations_rx_t rx2 = {"N3CALL-9", false, 0.0f, 0.0f, 0.0f, 1796477060u, -101.0f, -3.5f, 0, 0, "", "status"};
	stations_heard(&rx2, 65000);
	const station_t *st = stations_get(0);
	CHECK(stations_count() == 1 && st->frames == 2 && st->has_pos && st->lat == 50.1f && st->lon == 19.2f && st->alt == 300.0f,
			"a frame without position keeps the position: frames %u", (unsigned)st->frames);
	CHECK(st->heard_ms == 65000 && st->heard_unix == 1796477060u && st->rssi == -101.0f && st->snr == -3.5f
			&& strcmp(st->comment, "status") == 0 && st->via[0] == '\0' && st->table == '/' && st->symbol == 'b',
			"signal, time, path and comment of the last frame, symbol of the last position");
	stations_rx_t rx3 = {"N4CALL", false, 0, 0, 0, 0, -90.0f, 9.0f, 0, 0, NULL, "a comment that is much longer than the 28 bytes"};
	stations_heard(&rx3, 70000);
	CHECK(stations_count() == 2 && strcmp(stations_get(0)->call, "N4CALL") == 0 && !stations_get(0)->has_pos
			&& strlen(stations_get(0)->comment) == STATIONS_COMMENT_LEN - 1 && stations_get(0)->via[0] == '\0',
			"station without position listed (not on Circles), long comment cut");

	// Circles setting
	const circles_config_t *c = circles_get();
	CHECK(c->n_rings == 1 && c->radius_100m[0] == 250 && c->max_age_min == 60, "default: 25 km, 60 min");
	uint8_t s[12] = {3, 0, 30, 0, 100, 0, 250, 0, 0xF4, 0x01, 0, 0};  // 10, 25, 50 km, 30 min
	CHECK(circles_set_setting(s, 12) && c->n_rings == 3 && c->radius_100m[2] == 500 && c->max_age_min == 30, "3 rings");
	uint8_t bad1[12] = {2, 0, 0, 0, 250, 0, 100, 0, 0, 0, 0, 0};   // not increasing
	uint8_t bad2[12] = {1, 0, 0, 0, 250, 0, 100, 0, 0, 0, 0, 0};   // unused ring not zero
	uint8_t bad3[12] = {0, 0, 0, 0, 250, 0, 0, 0, 0, 0, 0, 0};     // no ring
	uint8_t bad4[12] = {1, 0, 0, 0, 0x11, 0x27, 0, 0, 0, 0, 0, 0}; // 1000.1 km
	CHECK(!circles_set_setting(bad1, 12) && !circles_set_setting(bad2, 12) && !circles_set_setting(bad3, 12)
			&& !circles_set_setting(bad4, 12) && !circles_set_setting(s, 11), "invalid settings rejected");
	CHECK(c->n_rings == 3, "old setting kept");
}

int main(void)
{
	test_send_receive();
	test_save_restore();
	test_stations();

	printf("test_messages: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
