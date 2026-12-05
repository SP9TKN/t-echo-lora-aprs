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
 * Host test of src/msglog.c (message log in flash) together with
 * src/messages.c. The flash is simulated in RAM: a write may only turn erased
 * bytes (0xFF) into data, an erase sets a whole page to 0xFF. Callsigns are
 * made up (N0CALL...N9CALL).
 */

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <nrf_error.h>
#include "messages.h"
#include "msglog.h"

static int fails = 0, checks = 0;
#define CHECK(c, ...) do { checks++; if(!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while(0)

// ---------------------------------------------------------------- simulated flash
static uint8_t flash[MSGLOG_SIZE];
static int writes, erases, overwrites, erase_count[MSGLOG_PAGES];
static int cut_next_write = -1; // power loss: only this many bytes of the next write reach the flash

static ret_code_t fl_write(uint32_t off, const void *data, uint32_t len)
{
	const uint8_t *d = data;
	if(off % 4 || len % 4 || off + len > MSGLOG_SIZE) {
		overwrites++;
		return NRF_ERROR_INVALID_ADDR;
	}

	uint32_t n = (cut_next_write >= 0) ? (uint32_t)cut_next_write : len;
	for(uint32_t i = 0; i < n; i++) {
		if(flash[off + i] != 0xFF) {
			overwrites++; // writing over data: a logic error
		}
		flash[off + i] &= d[i];
	}
	writes++;

	if(cut_next_write >= 0) {
		cut_next_write = -1; // no completion: the T-Echo is "off" until reboot()
		return NRF_SUCCESS;
	}
	msglog_done(true);
	return NRF_SUCCESS;
}

static ret_code_t fl_erase(uint8_t page)
{
	memset(flash + (uint32_t)page * MSGLOG_PAGE_SIZE, 0xFF, MSGLOG_PAGE_SIZE);
	erases++;
	erase_count[page]++;
	msglog_done(true);
	return NRF_SUCCESS;
}

static const msglog_flash_t F = { flash, fl_write, fl_erase };

// ---------------------------------------------------------------- messages environment
static bool clock_valid = true;
static void io_own(char *buf, size_t len) { snprintf(buf, len, "N0CALL-7"); }
static ret_code_t io_tx(const char *to, const char *text, const char *no) { (void)to; (void)text; (void)no; return NRF_SUCCESS; }
static bool io_time(uint32_t *t) { *t = 1796000000u; return clock_valid; }
static const messages_io_t io = { io_own, io_tx, io_time };

static bool rx(const char *tnc2, uint64_t now)
{
	uint8_t f[300];
	f[0] = '<'; f[1] = 0xFF; f[2] = 0x01;
	size_t n = strlen(tnc2);
	memcpy(f + 3, tnc2, n);
	return messages_on_rx(f, n + 3, now);
}

static void pump(void)
{
	for(int i = 0; i < 5000 && !msglog_idle(); i++) {
		msglog_process();
	}
}

static void reboot(void)
{
	messages_init(&io, 5);
	msglog_init(&F);
}

int main(void)
{
	uint32_t seq;
	memset(flash, 0xFF, sizeof(flash));

	// ---- empty log
	reboot();
	CHECK(messages_count() == 0 && msglog_idle(), "empty log: no messages, idle");

	// ---- a few messages survive a restart
	rx("N1CALL>APRS::N0CALL-7 :first{1}", 1000);
	rx("N2CALL-9>APRS::N0CALL-7 :second", 2000);
	clock_valid = false;
	rx("N3CALL>APRS::N0CALL-7 :no clock yet", 3000);
	clock_valid = true;
	CHECK(messages_send("N4CALL", "outgoing", 4000, &seq) == NRF_SUCCESS, "send");
	CHECK(!msglog_idle(), "unsaved messages: not idle");
	pump();
	CHECK(msglog_idle() && writes == 4, "4 records written: %d", writes);
	uint32_t seq_out = seq;

	reboot();
	CHECK(messages_count() == 4, "4 restored: %u", messages_count());
	CHECK(strcmp(messages_get(0)->text, "outgoing") == 0 && messages_get(0)->seq == seq_out
			&& messages_get(0)->state == MESSAGES_STATE_NO_ACK && !messages_tx_pending(),
			"pending message restored as no ack with its seq");
	CHECK(strcmp(messages_get(3)->text, "first") == 0 && strcmp(messages_get(3)->msgno, "1") == 0
			&& messages_get(3)->time_valid && messages_get(3)->time == 1796000000u, "oldest with number and time");
	CHECK(!messages_get(1)->time_valid && messages_get(1)->time == MESSAGES_TIME_UNKNOWN, "unknown time after restart");
	CHECK(msglog_idle(), "restored messages are not written again");
	rx("N4CALL>APRS::N0CALL-7 :after restart", 10000);
	CHECK(messages_get(0)->seq > seq_out, "numbering continues: %u > %u", messages_get(0)->seq, seq_out);
	pump();

	// ---- retries do not write, the final state writes one small record
	int w0 = writes;
	messages_send("N5CALL", "wait for ack", 20000, &seq);
	pump();
	CHECK(writes == w0 + 1, "new message: one record");
	messages_loop(20000);
	messages_loop(51000);
	CHECK(messages_get(0)->tries == 2 && msglog_idle(), "retries: nothing to write");
	char ack[64];
	snprintf(ack, sizeof(ack), "N5CALL>APRS::N0CALL-7 :ack%s", messages_get(0)->msgno);
	rx(ack, 52000);
	CHECK(messages_get(0)->state == MESSAGES_STATE_ACKED && !msglog_idle(), "ack: state to write");
	pump();
	CHECK(writes == w0 + 2, "state record written");
	reboot();
	CHECK(messages_get(0)->state == MESSAGES_STATE_ACKED && messages_get(0)->tries == 2, "acked after restart, tries 2");

	// ---- many messages: the ring wraps, the newest MESSAGES_STORE stay
	char text[MESSAGES_TEXT_MAX + 1];
	for(int i = 0; i < 600; i++) {
		char frame[200];
		snprintf(text, sizeof(text), "%04d %.62s", i, "long message text to fill the flash log quickly, it has 67 chars");
		text[MESSAGES_TEXT_MAX] = '\0';
		snprintf(frame, sizeof(frame), "N6CALL-1%d>APRS::N0CALL-7 :%s{AB%03d", i % 6, text, i % 1000);
		rx(frame, 100000 + (uint64_t)i * 1000);
		if(i % 7 == 0) {
			messages_send("N7CALL", "out", 100000 + (uint64_t)i * 1000, &seq);
			messages_loop(100000 + (uint64_t)i * 1000);
		}
		pump();
	}
	CHECK(erases > MSGLOG_PAGES, "ring wrapped: %d erases", erases);
	int emin = 1 << 30, emax = 0;
	for(int p = 0; p < MSGLOG_PAGES; p++) {
		if(erase_count[p] < emin) emin = erase_count[p];
		if(erase_count[p] > emax) emax = erase_count[p];
	}
	CHECK(emax - emin <= 1, "erases spread over all pages: %d..%d", emin, emax);
	char newest[MESSAGES_TEXT_MAX + 1];
	snprintf(newest, sizeof(newest), "%s", messages_get(0)->text);
	uint32_t newest_seq = messages_get(0)->seq;
	reboot();
	CHECK(messages_count() == MESSAGES_STORE, "%d restored: %u", MESSAGES_STORE, messages_count());
	CHECK(strcmp(messages_get(0)->text, newest) == 0 && messages_get(0)->seq == newest_seq, "newest restored");
	bool ordered = true;
	for(uint8_t i = 1; i < messages_count(); i++) {
		if(messages_get(i)->seq >= messages_get(i - 1)->seq) ordered = false;
	}
	CHECK(ordered, "restored in the right order");
	CHECK(messages_get(MESSAGES_STORE - 1)->seq == newest_seq - (MESSAGES_STORE - 1), "exactly the newest %d kept", MESSAGES_STORE);
	CHECK(overwrites == 0, "never wrote over data: %d", overwrites);

	// ---- power loss in the middle of a record
	rx("N8CALL>APRS::N0CALL-7 :saved before the power loss", 900000);
	pump();
	cut_next_write = 10;
	rx("N8CALL>APRS::N0CALL-7 :cut off by the power loss", 901000);
	msglog_process();
	reboot();
	CHECK(strcmp(messages_get(0)->text, "saved before the power loss") == 0, "damaged record ignored: %s", messages_get(0)->text);
	rx("N8CALL>APRS::N0CALL-7 :after the power loss", 902000);
	pump();
	reboot();
	CHECK(strcmp(messages_get(0)->text, "after the power loss") == 0
			&& strcmp(messages_get(1)->text, "saved before the power loss") == 0, "log continues after a damaged record");
	CHECK(overwrites == 0, "no write over the damaged bytes: %d", overwrites);

	// ---- garbage in a page (e.g. other firmware used the area)
	memset(flash, 0xFF, sizeof(flash));
	memset(flash + 3 * MSGLOG_PAGE_SIZE, 0x5A, MSGLOG_PAGE_SIZE);
	reboot();
	CHECK(messages_count() == 0, "garbage page: nothing restored");
	for(int i = 0; i < 200; i++) {
		char frame[200];
		snprintf(frame, sizeof(frame), "N9CALL>APRS::N0CALL-7 :%03d %s", i, "garbage test with a long text to fill the pages of the log");
		rx(frame, 1000000 + (uint64_t)i * 1000);
		pump();
	}
	reboot();
	CHECK(messages_count() == MESSAGES_STORE && strncmp(messages_get(0)->text, "199", 3) == 0, "log works across the garbage page");
	CHECK(overwrites == 0, "garbage page erased before use: %d", overwrites);

	// ---- a page that still holds a stored message is erased: the message is written again
	const message_t *m = messages_get(0);
	uint8_t page = m->stored_page;
	messages_log_page_erased(page);
	CHECK(!messages_get(0)->stored && !msglog_idle(), "message on an erased page: to be written again");
	pump();
	CHECK(messages_get(0)->stored && messages_get(0)->stored_page != 0xFF, "written again");
	reboot();
	bool unique = true;
	for(uint8_t i = 0; i < messages_count(); i++) {
		for(uint8_t j = i + 1; j < messages_count(); j++) {
			if(messages_get(i)->seq == messages_get(j)->seq) unique = false;
		}
	}
	CHECK(unique && messages_count() == MESSAGES_STORE, "a message written twice is restored once");

	// ---- messages of earlier firmware (old settings record) are taken over
	memset(flash, 0xFF, sizeof(flash));
	reboot();
	rx("N1CALL>APRS::N0CALL-7 :old firmware 1", 1000);
	rx("N2CALL>APRS::N0CALL-7 :old firmware 2", 2000);
	uint8_t old[MESSAGES_SAVE_MAX_LEN + 3];
	size_t old_len = messages_serialize(old, sizeof(old));
	messages_init(&io, 5); // new firmware: empty store, empty log
	msglog_init(&F);
	CHECK(messages_restore(old, old_len) && messages_count() == 2 && !msglog_idle(), "old record taken over, to be written");
	pump();
	reboot();
	CHECK(messages_count() == 2 && strcmp(messages_get(0)->text, "old firmware 2") == 0, "old messages now in the log");

	printf("test_msglog: %d checks, %d failed (%d writes, %d erases)\n", checks, fails, writes, erases);
	return fails ? 1 : 0;
}
