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
 * APRS text messages. See messages.h.
 */

#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <ctype.h>

#include <nrf_error.h>

#include "messages.h"

#define ACK_DELAY_MS       1500   // give digipeaters time to repeat the message before we ack
#define SAVE_VERSION          1   // format of messages_serialize()
#define REACK_MIN_MS      30000   // duplicates within this time are digipeater copies, not retries

// wait after each transmission of an outgoing message (the last one: until "no ack")
static const uint32_t RETRY_MS[MESSAGES_TX_TRIES] = {30000, 60000, 120000, 120000};

static const messages_io_t *m_io;

static message_t m_store[MESSAGES_STORE]; // ring buffer
static uint8_t   m_head;                  // next slot to fill
static uint8_t   m_count;
static uint32_t  m_seq;
static uint32_t  m_changes;
static uint16_t  m_msgno;                 // last used message number (1..999)


void messages_init(const messages_io_t *io, uint32_t seed)
{
	m_io = io;
	m_head = 0;
	m_count = 0;
	m_seq = 0;
	m_changes = 0;
	m_msgno = (uint16_t)(seed % 999);
}


static message_t *slot(uint8_t index) // 0 = newest
{
	return &m_store[(m_head + MESSAGES_STORE - 1 - index) % MESSAGES_STORE];
}


uint8_t messages_count(void)
{
	return m_count;
}


const message_t *messages_get(uint8_t index)
{
	return (index < m_count) ? slot(index) : NULL;
}


uint32_t messages_change_count(void)
{
	return m_changes;
}


uint8_t messages_pending_count(void)
{
	uint8_t n = 0;
	for(uint8_t i = 0; i < m_count; i++) {
		const message_t *m = slot(i);
		if(m->dir == MESSAGES_DIR_OUT && m->state == MESSAGES_STATE_PENDING) {
			n++;
		}
	}
	return n;
}


bool messages_tx_pending(void)
{
	return messages_pending_count() > 0;
}


bool messages_valid_call(const char *call)
{
	size_t n = strlen(call);
	if(n < 1 || n > MESSAGES_CALL_MAX) {
		return false;
	}

	for(size_t i = 0; i < n; i++) {
		char c = call[i];
		if(!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-')) {
			return false;
		}
	}
	return true;
}


bool messages_valid_text(const char *text)
{
	size_t n = strlen(text);
	if(n < 1 || n > MESSAGES_TEXT_MAX) {
		return false;
	}

	for(size_t i = 0; i < n; i++) {
		unsigned char c = (unsigned char)text[i];
		if(c < 0x20 || c > 0x7E || c == '|' || c == '~' || c == '{') {
			return false;
		}
	}
	return true;
}


/* New entry; the oldest message is dropped when the store is full. */
static message_t *new_message(uint64_t now_ms)
{
	message_t *m = &m_store[m_head];
	m_head = (m_head + 1) % MESSAGES_STORE;
	if(m_count < MESSAGES_STORE) {
		m_count++;
	}

	memset(m, 0, sizeof(*m));
	m->seq = ++m_seq;
	m->time_valid = m_io->get_unix_time(&m->time);
	if(!m->time_valid) {
		m->time = (uint32_t)(now_ms / 1000);
	}
	return m;
}


bool messages_on_rx(const uint8_t *frame, size_t len, uint64_t now_ms)
{
	char own[16];
	m_io->get_own_call(own, sizeof(own));

	if(!own[0] || len < 4 || frame[0] != '<' || frame[1] != 0xFF || frame[2] != 0x01) {
		return false;
	}

	char buf[256];
	size_t n = len - 3;
	if(n > sizeof(buf) - 1) {
		n = sizeof(buf) - 1;
	}
	memcpy(buf, frame + 3, n);
	buf[n] = '\0';

	// source call: everything before '>'
	char *gt = strchr(buf, '>');
	if(!gt || gt == buf || (size_t)(gt - buf) > MESSAGES_CALL_MAX) {
		return false;
	}

	char src[MESSAGES_CALL_MAX + 1];
	memcpy(src, buf, gt - buf);
	src[gt - buf] = '\0';

	// information field after the path; APRS messages start with ':'
	char *info = strchr(gt, ':');
	if(!info || info[1] != ':') {
		return false;
	}
	info++;

	// ":ADDRESSEE:" with the addressee padded to 9 characters
	if(strlen(info) < 11 || info[10] != ':') {
		return false;
	}

	char addr[MESSAGES_CALL_MAX + 1];
	memcpy(addr, info + 1, MESSAGES_CALL_MAX);
	addr[MESSAGES_CALL_MAX] = '\0';
	for(int i = MESSAGES_CALL_MAX - 1; i >= 0 && addr[i] == ' '; i--) {
		addr[i] = '\0';
	}

	if(strcasecmp(addr, own) != 0 || strcasecmp(src, own) == 0) {
		return false; // not for us (or our own message heard back)
	}

	char text[96];
	strncpy(text, info + 11, sizeof(text) - 1);
	text[sizeof(text) - 1] = '\0';

	size_t tl = strlen(text);
	while(tl > 0 && (text[tl - 1] == '\r' || text[tl - 1] == '\n' || text[tl - 1] == ' ')) {
		text[--tl] = '\0';
	}

	// acknowledgement or rejection of one of our messages: "ackNNNNN" / "rejNNNNN"
	if(tl >= 4 && tl <= 3 + MESSAGES_NO_MAX
			&& (strncasecmp(text, "ack", 3) == 0 || strncasecmp(text, "rej", 3) == 0)) {
		bool ack = (tolower((unsigned char)text[0]) == 'a');

		for(uint8_t i = 0; i < m_count; i++) {
			message_t *m = slot(i);
			if(m->dir == MESSAGES_DIR_OUT && m->state == MESSAGES_STATE_PENDING
					&& strcasecmp(m->peer, src) == 0 && strcmp(m->msgno, text + 3) == 0) {
				m->state = ack ? MESSAGES_STATE_ACKED : MESSAGES_STATE_REJECTED;
				m_changes++;
				break;
			}
		}
		return false;
	}

	// message number "{NNNNN" at the end ("{MM}AA" reply-ack format: cut at '}')
	char msgno[MESSAGES_NO_MAX + 1] = "";
	char *brace = strrchr(text, '{');
	if(brace) {
		size_t k = 0;
		for(const char *p = brace + 1; *p && *p != '}' && k < MESSAGES_NO_MAX; p++) {
			if(!isalnum((unsigned char)*p)) {
				break;
			}
			msgno[k++] = *p;
		}
		msgno[k] = '\0';
		*brace = '\0';
		tl = strlen(text);
	}

	// printable ASCII only, APRS length limit
	for(size_t i = 0; i < tl; i++) {
		if((unsigned char)text[i] < 0x20 || (unsigned char)text[i] > 0x7E) {
			text[i] = '?';
		}
	}
	if(tl > MESSAGES_TEXT_MAX) {
		text[MESSAGES_TEXT_MAX] = '\0';
	}

	// duplicate: a retry of the sender (our ack got lost) or a copy via a digipeater
	for(uint8_t i = 0; i < m_count; i++) {
		message_t *m = slot(i);
		if(m->dir == MESSAGES_DIR_IN && strcasecmp(m->peer, src) == 0
				&& strcmp(m->msgno, msgno) == 0 && strcmp(m->text, text) == 0) {
			if(msgno[0] && !m->ack_due && (now_ms - m->last_ack_ms) >= REACK_MIN_MS) {
				m->ack_due = true;
				m->next_ms = now_ms + ACK_DELAY_MS;
			}
			return false;
		}
	}

	message_t *m = new_message(now_ms);
	m->dir = MESSAGES_DIR_IN;
	m->state = MESSAGES_STATE_RECEIVED;
	strcpy(m->peer, src);
	strcpy(m->msgno, msgno);

	size_t text_len = strlen(text);
	if(text_len > MESSAGES_TEXT_MAX) {
		text_len = MESSAGES_TEXT_MAX;
	}
	memcpy(m->text, text, text_len);
	m->text[text_len] = '\0';

	if(msgno[0]) {
		m->ack_due = true;
		m->next_ms = now_ms + ACK_DELAY_MS;
	}

	m_changes++;
	return true;
}


ret_code_t messages_send(const char *addressee, const char *text, uint64_t now_ms, uint32_t *p_seq)
{
	if(!messages_valid_call(addressee)) {
		return NRF_ERROR_INVALID_PARAM;
	}

	if(!messages_valid_text(text)) {
		return NRF_ERROR_INVALID_DATA;
	}

	char own[16];
	m_io->get_own_call(own, sizeof(own));
	if(!own[0]) {
		return NRF_ERROR_INVALID_STATE;
	}

	if(messages_pending_count() >= MESSAGES_MAX_PENDING) {
		return NRF_ERROR_NO_MEM;
	}

	message_t *m = new_message(now_ms);
	m->dir = MESSAGES_DIR_OUT;
	m->state = MESSAGES_STATE_PENDING;
	strcpy(m->peer, addressee);
	strcpy(m->text, text);

	m_msgno = (uint16_t)((m_msgno % 999) + 1);
	snprintf(m->msgno, sizeof(m->msgno), "%u", (unsigned)m_msgno);

	m->next_ms = now_ms; // transmit as soon as the radio is free
	m_changes++;

	if(p_seq) {
		*p_seq = m->seq;
	}
	return NRF_SUCCESS;
}


bool messages_loop(uint64_t now_ms)
{
	bool changed = false;

	// acks for received messages first
	for(uint8_t i = 0; i < m_count; i++) {
		message_t *m = slot(i);
		if(m->dir == MESSAGES_DIR_IN && m->ack_due && now_ms >= m->next_ms) {
			char ack[4 + MESSAGES_NO_MAX];
			snprintf(ack, sizeof(ack), "ack%s", m->msgno);

			ret_code_t err_code = m_io->transmit(m->peer, ack, "");
			if(err_code == NRF_ERROR_BUSY) {
				return changed; // radio busy: next time
			}

			m->ack_due = false;
			m->last_ack_ms = now_ms;
			return changed; // one transmission per call
		}
	}

	// outgoing messages, oldest first
	for(uint8_t i = m_count; i-- > 0; ) {
		message_t *m = slot(i);
		if(m->dir != MESSAGES_DIR_OUT || m->state != MESSAGES_STATE_PENDING || now_ms < m->next_ms) {
			continue;
		}

		if(m->tries >= MESSAGES_TX_TRIES) {
			m->state = MESSAGES_STATE_NO_ACK;
			m_changes++;
			changed = true;
			continue;
		}

		ret_code_t err_code = m_io->transmit(m->peer, m->text, m->msgno);
		if(err_code == NRF_ERROR_BUSY) {
			return changed;
		}

		if(err_code != NRF_SUCCESS) {
			// cannot be sent at all (e.g. no callsign)
			m->state = MESSAGES_STATE_NO_ACK;
		} else {
			m->next_ms = now_ms + RETRY_MS[m->tries];
			m->tries++;
		}

		m_changes++;
		return true;
	}

	return changed;
}


size_t messages_serialize(uint8_t *buf, size_t buf_len)
{
	if(buf_len < MESSAGES_SAVE_MAX_LEN) {
		return 0;
	}

	uint8_t n = (m_count < MESSAGES_SAVED) ? m_count : MESSAGES_SAVED;
	size_t len = 0;

	buf[len++] = SAVE_VERSION;
	buf[len++] = n;

	for(uint8_t i = n; i-- > 0; ) { // oldest first
		const message_t *m = slot(i);
		uint8_t state = m->state;
		uint8_t tries = m->tries;

		if(m->dir == MESSAGES_DIR_OUT && state == MESSAGES_STATE_PENDING) {
			state = MESSAGES_STATE_NO_ACK; // what it becomes after a restart
			tries = MESSAGES_TX_TRIES;
		}

		buf[len++] = (uint8_t)((m->dir & 0x01) | (m->time_valid ? 0x02 : 0x00) | ((state & 0x07) << 4));
		buf[len++] = tries;
		for(uint8_t k = 0; k < 4; k++) {
			buf[len++] = (uint8_t)(m->time >> (8 * k));
		}

		const char *strings[3] = {m->peer, m->msgno, m->text};
		for(uint8_t k = 0; k < 3; k++) {
			size_t sl = strlen(strings[k]);
			buf[len++] = (uint8_t)sl;
			memcpy(buf + len, strings[k], sl);
			len += sl;
		}
	}

	return len;
}


static bool read_string(const uint8_t *data, size_t len, size_t *p_pos, char *out, size_t max_len)
{
	if(*p_pos >= len) {
		return false;
	}

	size_t sl = data[(*p_pos)++];
	if(sl > max_len || *p_pos + sl > len) {
		return false;
	}

	memcpy(out, data + *p_pos, sl);
	out[sl] = '\0';
	*p_pos += sl;
	return true;
}


bool messages_restore(const uint8_t *data, size_t len)
{
	if(len < 2 || data[0] != SAVE_VERSION || data[1] > MESSAGES_SAVED) {
		return false;
	}

	// pass 0 only checks, pass 1 stores: invalid data restores nothing
	for(uint8_t pass = 0; pass < 2; pass++) {
		size_t pos = 2;

		for(uint8_t i = 0; i < data[1]; i++) {
			message_t m;
			memset(&m, 0, sizeof(m));

			if(pos + 6 > len) {
				return false;
			}

			uint8_t flags = data[pos++];
			m.dir = flags & 0x01;
			m.time_valid = (flags & 0x02) != 0;
			m.state = (flags >> 4) & 0x07;
			m.tries = data[pos++];
			m.time = (uint32_t)data[pos] | ((uint32_t)data[pos + 1] << 8)
				| ((uint32_t)data[pos + 2] << 16) | ((uint32_t)data[pos + 3] << 24);
			pos += 4;

			if(!read_string(data, len, &pos, m.peer, MESSAGES_CALL_MAX)
					|| !read_string(data, len, &pos, m.msgno, MESSAGES_NO_MAX)
					|| !read_string(data, len, &pos, m.text, MESSAGES_TEXT_MAX)) {
				return false;
			}

			bool incoming = (m.dir == MESSAGES_DIR_IN);
			if(m.peer[0] == '\0' || m.state > MESSAGES_STATE_NO_ACK || m.tries > MESSAGES_TX_TRIES
					|| incoming != (m.state == MESSAGES_STATE_RECEIVED)) {
				return false;
			}

			if(pass == 1) {
				if(m.state == MESSAGES_STATE_PENDING) {
					m.state = MESSAGES_STATE_NO_ACK;
				}
				if(!m.time_valid) {
					m.time = MESSAGES_TIME_UNKNOWN; // seconds since a start that is over
				}

				message_t *dst = &m_store[m_head];
				m_head = (m_head + 1) % MESSAGES_STORE;
				if(m_count < MESSAGES_STORE) {
					m_count++;
				}
				*dst = m;
				dst->seq = ++m_seq;
			}
		}

		if(len - pos > 3) {
			return false; // more than flash padding left over
		}
	}

	return true;
}


void messages_persist_state(const message_t *m, uint8_t *p_state, uint8_t *p_tries)
{
	if(m->dir == MESSAGES_DIR_OUT && m->state == MESSAGES_STATE_PENDING) {
		*p_state = MESSAGES_STATE_NO_ACK;
		*p_tries = MESSAGES_TX_TRIES;
	} else {
		*p_state = m->state;
		*p_tries = m->tries;
	}
}


const message_t *messages_next_unsaved(bool *p_full)
{
	for(uint8_t i = m_count; i-- > 0; ) { // oldest first
		const message_t *m = slot(i);
		uint8_t state, tries;
		messages_persist_state(m, &state, &tries);

		if(!m->stored || state != m->stored_state || tries != m->stored_tries) {
			if(p_full) {
				*p_full = !m->stored;
			}
			return m;
		}
	}
	return NULL;
}


static message_t *find_seq(uint32_t seq)
{
	for(uint8_t i = 0; i < m_count; i++) {
		message_t *m = slot(i);
		if(m->seq == seq) {
			return m;
		}
	}
	return NULL;
}


void messages_mark_saved(uint32_t seq, bool full, uint8_t page, uint8_t state, uint8_t tries)
{
	message_t *m = find_seq(seq);
	if(!m) {
		return; // dropped from the store meanwhile
	}

	if(full) {
		m->stored = true;
		m->stored_page = page;
	}
	m->stored_state = state;
	m->stored_tries = tries;
}


void messages_log_page_erased(uint8_t page)
{
	for(uint8_t i = 0; i < m_count; i++) {
		message_t *m = slot(i);
		if(m->stored && m->stored_page == page) {
			m->stored = false;
		}
	}
}


void messages_load(const message_t *src, uint8_t page)
{
	message_t *m = find_seq(src->seq);
	if(!m) {
		m = &m_store[m_head];
		m_head = (m_head + 1) % MESSAGES_STORE;
		if(m_count < MESSAGES_STORE) {
			m_count++;
		}
	}

	*m = *src;
	if(m->dir == MESSAGES_DIR_OUT && m->state == MESSAGES_STATE_PENDING) {
		m->state = MESSAGES_STATE_NO_ACK;
	}
	if(!m->time_valid) {
		m->time = MESSAGES_TIME_UNKNOWN; // seconds since a start that is over
	}
	m->next_ms = 0;
	m->last_ack_ms = 0;
	m->ack_due = false;
	m->stored = true;
	m->stored_page = page;
	m->stored_state = m->state;
	m->stored_tries = m->tries;

	if(m->seq > m_seq) {
		m_seq = m->seq;
	}
}


void messages_fix_times(uint32_t unix_now, uint32_t uptime_now)
{
	for(uint8_t i = 0; i < m_count; i++) {
		message_t *m = slot(i);
		if(!m->time_valid && m->time != MESSAGES_TIME_UNKNOWN && m->time <= uptime_now
				&& unix_now > uptime_now - m->time) {
			m->time = unix_now - (uptime_now - m->time);
			m->time_valid = true;
			m->stored = false; // the log gets the record with the real time
			m_changes++;
		}
	}
}


void messages_load_state(uint32_t seq, uint8_t state, uint8_t tries)
{
	message_t *m = find_seq(seq);
	if(!m || m->dir != MESSAGES_DIR_OUT
			|| state < MESSAGES_STATE_ACKED || state > MESSAGES_STATE_NO_ACK || tries > MESSAGES_TX_TRIES) {
		return;
	}

	m->state = state;
	m->tries = tries;
	m->stored_state = state;
	m->stored_tries = tries;
}
