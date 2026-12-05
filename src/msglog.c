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
 * Message log in flash. See msglog.h.
 */

#include <string.h>

#include <nrf_error.h>

#include "msglog.h"
#include "messages.h"

#define MAGIC         0x4D47u
#define TYPE_MESSAGE  1
#define TYPE_STATE    2
#define HDR_LEN       8
#define CRC_LEN       4
#define MAX_PAYLOAD   (4 + 1 + 1 + 4 + 3 + MESSAGES_CALL_MAX + MESSAGES_NO_MAX + MESSAGES_TEXT_MAX)
#define PAD4(n)       (((uint32_t)(n) + 3u) & ~3u)
#define REC_SIZE(len) (HDR_LEN + PAD4(len) + CRC_LEN)

typedef enum { OP_NONE, OP_WRITE, OP_ERASE } op_t;

static const msglog_flash_t *m_flash;
static uint8_t  m_page;         // page that is written now
static uint32_t m_off;          // next free offset in m_page
static uint32_t m_lseq;         // sequence number of the next record
static bool     m_busy;         // an operation is running
static op_t     m_op;
static uint8_t  m_erase_page;
static volatile bool m_done;    // set by msglog_done()
static volatile bool m_done_ok;

static struct {
	uint32_t seq;
	bool     full;
	uint8_t  state;
	uint8_t  tries;
	uint32_t size;
} m_pending;

// the record being written (must stay unchanged until the write has completed)
static uint32_t m_buf[REC_SIZE(MAX_PAYLOAD) / 4];


static uint32_t crc32(const uint8_t *p, uint32_t n)
{
	uint32_t crc = 0xFFFFFFFFu;
	while(n--) {
		crc ^= *p++;
		for(uint8_t k = 0; k < 8; k++) {
			crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
		}
	}
	return ~crc;
}


static uint32_t get32(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}


static void put32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
	p[2] = (uint8_t)(v >> 16);
	p[3] = (uint8_t)(v >> 24);
}


static const uint8_t *page_ptr(uint8_t page)
{
	return m_flash->base + (uint32_t)page * MSGLOG_PAGE_SIZE;
}


/* Size of the valid record at this offset, 0 if there is none. */
static uint32_t record_at(uint8_t page, uint32_t off, uint8_t *p_type, uint8_t *p_len, uint32_t *p_lseq)
{
	if(off + HDR_LEN + CRC_LEN > MSGLOG_PAGE_SIZE) {
		return 0;
	}

	const uint8_t *r = page_ptr(page) + off;
	uint32_t hdr = get32(r);
	uint8_t type = (uint8_t)(hdr >> 8);
	uint8_t len = (uint8_t)hdr;

	if((hdr >> 16) != MAGIC || (type != TYPE_MESSAGE && type != TYPE_STATE) || len > MAX_PAYLOAD) {
		return 0;
	}

	uint32_t size = REC_SIZE(len);
	if(off + size > MSGLOG_PAGE_SIZE || crc32(r, HDR_LEN + len) != get32(r + HDR_LEN + PAD4(len))) {
		return 0;
	}

	*p_type = type;
	*p_len = len;
	*p_lseq = get32(r + 4);
	return size;
}


static bool page_erased(uint8_t page)
{
	const uint8_t *p = page_ptr(page);
	for(uint32_t i = 0; i < MSGLOG_PAGE_SIZE; i++) {
		if(p[i] != 0xFF) {
			return false;
		}
	}
	return true;
}


static bool read_string(const uint8_t *p, uint8_t len, uint8_t *p_pos, char *out, uint8_t max_len)
{
	if(*p_pos >= len) {
		return false;
	}

	uint8_t sl = p[(*p_pos)++];
	if(sl > max_len || *p_pos + sl > len) {
		return false;
	}

	memcpy(out, p + *p_pos, sl);
	out[sl] = '\0';
	*p_pos += sl;
	return true;
}


/* Apply one record during the replay at startup. */
static void apply(uint8_t page, const uint8_t *payload, uint8_t type, uint8_t len)
{
	if(type == TYPE_STATE) {
		if(len >= 6) {
			messages_load_state(get32(payload), payload[4], payload[5]);
		}
		return;
	}

	message_t m;
	memset(&m, 0, sizeof(m));
	if(len < 13) {
		return;
	}

	m.seq = get32(payload);
	m.dir = payload[4] & 0x01;
	m.time_valid = (payload[4] & 0x02) != 0;
	m.state = (payload[4] >> 4) & 0x07;
	m.tries = payload[5];
	m.time = get32(payload + 6);

	uint8_t pos = 10;
	if(!read_string(payload, len, &pos, m.peer, MESSAGES_CALL_MAX)
			|| !read_string(payload, len, &pos, m.msgno, MESSAGES_NO_MAX)
			|| !read_string(payload, len, &pos, m.text, MESSAGES_TEXT_MAX)) {
		return;
	}

	bool incoming = (m.dir == MESSAGES_DIR_IN);
	if(m.peer[0] == '\0' || m.state > MESSAGES_STATE_NO_ACK || m.tries > MESSAGES_TX_TRIES
			|| incoming != (m.state == MESSAGES_STATE_RECEIVED)) {
		return;
	}

	messages_load(&m, page);
}


void msglog_init(const msglog_flash_t *flash)
{
	uint32_t first[MSGLOG_PAGES], last[MSGLOG_PAGES], end[MSGLOG_PAGES];
	bool used[MSGLOG_PAGES], broken[MSGLOG_PAGES], replayed[MSGLOG_PAGES];
	uint32_t max_lseq = 0;
	int head = -1;

	m_flash = flash;
	m_busy = false;
	m_done = false;
	m_op = OP_NONE;

	// scan every page up to the first free or damaged place
	for(uint8_t p = 0; p < MSGLOG_PAGES; p++) {
		uint32_t off = 0;
		used[p] = false;
		broken[p] = false;
		replayed[p] = false;

		while(off + HDR_LEN + CRC_LEN <= MSGLOG_PAGE_SIZE) {
			if(get32(page_ptr(p) + off) == 0xFFFFFFFFu) {
				break; // free from here
			}

			uint8_t type, len;
			uint32_t lseq;
			uint32_t size = record_at(p, off, &type, &len, &lseq);
			if(size == 0) {
				broken[p] = true; // cut off by a power loss (or garbage): nothing more on this page
				break;
			}

			if(!used[p]) {
				first[p] = lseq;
				used[p] = true;
			}
			last[p] = lseq;
			off += size;
		}
		end[p] = off;

		if(used[p] && (head < 0 || last[p] > max_lseq)) {
			max_lseq = last[p];
			head = p;
		}
	}

	// replay, oldest page first
	for(uint8_t k = 0; k < MSGLOG_PAGES; k++) {
		int oldest = -1;
		for(uint8_t p = 0; p < MSGLOG_PAGES; p++) {
			if(used[p] && !replayed[p] && (oldest < 0 || first[p] < first[oldest])) {
				oldest = p;
			}
		}
		if(oldest < 0) {
			break;
		}
		replayed[oldest] = true;

		uint32_t off = 0;
		while(off < end[oldest]) {
			uint8_t type, len;
			uint32_t lseq;
			uint32_t size = record_at((uint8_t)oldest, off, &type, &len, &lseq);
			if(size == 0) {
				break;
			}
			apply((uint8_t)oldest, page_ptr((uint8_t)oldest) + off + HDR_LEN, type, len);
			off += size;
		}
	}

	if(head < 0) {
		// empty log: the first record goes to page 0 (erased first if needed)
		m_page = MSGLOG_PAGES - 1;
		m_off = MSGLOG_PAGE_SIZE;
		m_lseq = 1;
	} else {
		m_page = (uint8_t)head;
		m_off = broken[head] ? MSGLOG_PAGE_SIZE : end[head];
		m_lseq = max_lseq + 1;
	}
}


/* Build the record for message m into m_buf; returns its size. */
static uint32_t build(const message_t *m, bool full, uint8_t state, uint8_t tries)
{
	uint8_t *b = (uint8_t *)m_buf;
	uint8_t *p = b + HDR_LEN;
	uint8_t len;

	put32(p, m->seq);
	if(full) {
		p[4] = (uint8_t)((m->dir & 0x01) | (m->time_valid ? 0x02 : 0x00) | ((state & 0x07) << 4));
		p[5] = tries;
		put32(p + 6, m->time);
		len = 10;

		const char *strings[3] = {m->peer, m->msgno, m->text};
		for(uint8_t k = 0; k < 3; k++) {
			size_t sl = strlen(strings[k]);
			p[len++] = (uint8_t)sl;
			memcpy(p + len, strings[k], sl);
			len += (uint8_t)sl;
		}
	} else {
		p[4] = state;
		p[5] = tries;
		len = 6;
	}

	put32(b, (MAGIC << 16) | ((uint32_t)(full ? TYPE_MESSAGE : TYPE_STATE) << 8) | len);
	put32(b + 4, m_lseq);
	memset(p + len, 0xFF, PAD4(len) - len);
	put32(b + HDR_LEN + PAD4(len), crc32(b, HDR_LEN + len));

	return REC_SIZE(len);
}


static void finish(bool ok)
{
	m_busy = false;

	if(m_op == OP_ERASE) {
		if(ok) {
			m_page = m_erase_page;
			m_off = 0;
		}
	} else if(m_op == OP_WRITE) {
		if(ok) {
			messages_mark_saved(m_pending.seq, m_pending.full, m_page, m_pending.state, m_pending.tries);
			m_off += m_pending.size;
			m_lseq++;
		} else {
			m_off = MSGLOG_PAGE_SIZE; // the page may be partly written: continue on the next one
		}
	}

	m_op = OP_NONE;
}


void msglog_process(void)
{
	if(!m_flash) {
		return;
	}

	if(m_done) {
		m_done = false;
		finish(m_done_ok);
	}

	if(m_busy) {
		return;
	}

	bool full;
	const message_t *m = messages_next_unsaved(&full);
	if(!m) {
		return;
	}

	uint8_t state, tries;
	messages_persist_state(m, &state, &tries);
	uint32_t size = build(m, full, state, tries);

	if(m_off + size > MSGLOG_PAGE_SIZE) {
		uint8_t next = (uint8_t)((m_page + 1) % MSGLOG_PAGES);
		if(!page_erased(next)) {
			// the oldest records: messages that still have their full record there are written again
			messages_log_page_erased(next);
			if(m_flash->erase(next) == NRF_SUCCESS) {
				m_busy = true;
				m_op = OP_ERASE;
				m_erase_page = next;
			}
			return;
		}
		m_page = next;
		m_off = 0;
	}

	if(m_flash->write((uint32_t)m_page * MSGLOG_PAGE_SIZE + m_off, m_buf, size) == NRF_SUCCESS) {
		m_busy = true;
		m_op = OP_WRITE;
		m_pending.seq = m->seq;
		m_pending.full = full;
		m_pending.state = state;
		m_pending.tries = tries;
		m_pending.size = size;
	}
}


void msglog_done(bool success)
{
	m_done_ok = success;
	m_done = true;
}


bool msglog_idle(void)
{
	return m_flash == NULL || (!m_busy && !m_done && messages_next_unsaved(NULL) == NULL);
}


#ifndef MSGLOG_HOST_TEST
#include "nrf_fstorage.h"
#include "nrf_fstorage_sd.h"

static void fs_evt_handler(nrf_fstorage_evt_t *p_evt)
{
	msglog_done(p_evt->result == NRF_SUCCESS);
}

NRF_FSTORAGE_DEF(nrf_fstorage_t m_msglog_fs) = {
	.evt_handler = fs_evt_handler,
	.start_addr  = MSGLOG_START,
	.end_addr    = MSGLOG_START + MSGLOG_SIZE,
};

static ret_code_t nrf_write(uint32_t offset, const void *data, uint32_t len)
{
	return nrf_fstorage_write(&m_msglog_fs, MSGLOG_START + offset, data, len, NULL);
}

static ret_code_t nrf_erase(uint8_t page)
{
	return nrf_fstorage_erase(&m_msglog_fs, MSGLOG_START + (uint32_t)page * MSGLOG_PAGE_SIZE, 1, NULL);
}

const msglog_flash_t msglog_nrf_flash = {
	.base  = (const uint8_t *)MSGLOG_START,
	.write = nrf_write,
	.erase = nrf_erase,
};

ret_code_t msglog_flash_init(void)
{
	return nrf_fstorage_init(&m_msglog_fs, &nrf_fstorage_sd, NULL);
}
#endif
