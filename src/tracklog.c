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
 * Track log in flash. See tracklog.h.
 *
 * The firmware calls the functions that change the log one at a time (main
 * loop, Bluetooth and buttons inside a critical region); tracklog_done() only
 * sets flags.
 */

#include <string.h>
#include <math.h>

#include <nrf_error.h>

#include "tracklog.h"

#define QUEUE_LEN   6  // records waiting for the flash
#define MAX_TRIES   3  // attempts per flash operation
#define SEQ_NONE    0xFFFF

typedef enum { PG_FREE, PG_DIRTY, PG_USED, PG_ERASE } pg_state_t;
typedef enum { OP_NONE, OP_WRITE, OP_HEADER, OP_ERASE } op_t;

typedef struct {
	uint32_t id;
	uint32_t start_time;   // time of the start marker
	uint32_t t0, t1;       // first and last point
	uint32_t points;
	float    dist;         // meters
	int16_t  last_page;    // page appended last (-1: none yet)
	uint16_t last_seq;
	bool     has_last;     // previous point, for the distance
	float    last_lat, last_lon;
} track_t;

typedef struct {
	uint32_t rec[TRACKLOG_REC_LEN / 4]; // must stay unchanged while it is written
	uint32_t id;
} qrec_t;

static const tracklog_flash_t *m_flash;

static uint8_t  m_pg_state[TRACKLOG_PAGES];
static uint32_t m_pg_id[TRACKLOG_PAGES];
static uint16_t m_pg_seq[TRACKLOG_PAGES];
static uint16_t m_pg_used[TRACKLOG_PAGES];     // records written after the header

static track_t  m_tracks[TRACKLOG_MAX_TRACKS]; // oldest first (increasing id)
static uint8_t  m_n_tracks;
static uint32_t m_next_id;
static uint8_t  m_alloc_hint;                  // pages are taken in turns (wear levelling)

static bool     m_recording;
static uint32_t m_rec_id;

// flash operations, one at a time
static bool     m_busy;
static op_t     m_op;
static uint8_t  m_op_page;
static uint8_t  m_tries;
static volatile bool m_done;                   // set by tracklog_done()
static volatile bool m_done_ok;

static qrec_t   m_queue[QUEUE_LEN];
static uint8_t  m_q_head;
static uint8_t  m_q_len;
static uint32_t m_header[TRACKLOG_REC_LEN / 4];
static uint32_t m_hdr_id;
static uint16_t m_hdr_seq;

// choice of the points
static bool     m_have_last;                   // a point was stored in this recording
static uint32_t m_last_t;
static float    m_last_lat, m_last_lon;
static uint32_t m_last_fix_t;                  // time of the last valid fix (0: none yet)
static uint8_t  m_next_flags;                  // flags of the next point


static uint8_t crc8(const uint8_t *p, uint8_t n)
{
	uint8_t crc = 0;
	while(n--) {
		crc ^= *p++;
		for(uint8_t k = 0; k < 8; k++) {
			crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
		}
	}
	return crc;
}


static uint32_t get32(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}


static uint16_t get16(const uint8_t *p)
{
	return (uint16_t)(p[0] | (p[1] << 8));
}


static void put32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
	p[2] = (uint8_t)(v >> 16);
	p[3] = (uint8_t)(v >> 24);
}


static void put16(uint8_t *p, uint16_t v)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
}


static const uint8_t *slot_ptr(uint8_t page, uint16_t slot)
{
	return m_flash->base + (uint32_t)page * TRACKLOG_PAGE_SIZE + (uint32_t)slot * TRACKLOG_REC_LEN;
}


static bool erased(const uint8_t *p, uint32_t n)
{
	for(uint32_t i = 0; i < n; i++) {
		if(p[i] != 0xFF) {
			return false;
		}
	}
	return true;
}


static uint32_t header_check(uint32_t id, uint16_t seq)
{
	return ~(TRACKLOG_MAGIC ^ id ^ ((uint32_t)seq | ((uint32_t)TRACKLOG_VERSION << 16)));
}


static bool record_valid(const uint8_t *r)
{
	return crc8(r, TRACKLOG_REC_LEN - 1) == r[TRACKLOG_REC_LEN - 1];
}


static float distance_m(float lat1, float lon1, float lat2, float lon2)
{
	const float m_per_deg = 111195.0f; // mean Earth radius 6371 km
	float dy = (lat2 - lat1) * m_per_deg;
	float dx = (lon2 - lon1) * m_per_deg * cosf((lat1 + lat2) * 0.5f * 0.0174532925f);
	return sqrtf(dx * dx + dy * dy);
}


/* ---------------------------------------------------------------- tracks and pages */

static int track_find(uint32_t id)
{
	for(uint8_t i = 0; i < m_n_tracks; i++) {
		if(m_tracks[i].id == id) {
			return i;
		}
	}
	return -1;
}


static track_t *track_add(uint32_t id)
{
	if(m_n_tracks >= TRACKLOG_MAX_TRACKS) {
		return NULL;
	}

	// keep the order by id (the newest last)
	uint8_t i = m_n_tracks;
	while(i > 0 && m_tracks[i - 1].id > id) {
		m_tracks[i] = m_tracks[i - 1];
		i--;
	}

	memset(&m_tracks[i], 0, sizeof(m_tracks[i]));
	m_tracks[i].id = id;
	m_tracks[i].last_page = -1;
	m_n_tracks++;
	return &m_tracks[i];
}


static void track_remove(uint8_t i)
{
	memmove(&m_tracks[i], &m_tracks[i + 1], (size_t)(m_n_tracks - i - 1) * sizeof(m_tracks[0]));
	m_n_tracks--;
}


/* Pages of a track, by their number within the track. */
static uint8_t pages_of(uint32_t id, uint8_t *out)
{
	uint8_t n = 0;
	for(uint8_t p = 0; p < TRACKLOG_PAGES; p++) {
		if(m_pg_state[p] != PG_USED || m_pg_id[p] != id) {
			continue;
		}
		uint8_t k = n++;
		while(k > 0 && m_pg_seq[out[k - 1]] > m_pg_seq[p]) {
			out[k] = out[k - 1];
			k--;
		}
		out[k] = p;
	}
	return n;
}


/* Pages that can take a new track (erased, or erased before use). */
static uint8_t pages_available(void)
{
	uint8_t n = 0;
	for(uint8_t p = 0; p < TRACKLOG_PAGES; p++) {
		if(m_pg_state[p] != PG_USED) {
			n++;
		}
	}
	return n;
}


static uint8_t pages_used(void)
{
	return (uint8_t)(TRACKLOG_PAGES - pages_available());
}


static bool erase_pending(void)
{
	for(uint8_t p = 0; p < TRACKLOG_PAGES; p++) {
		if(m_pg_state[p] == PG_ERASE) {
			return true;
		}
	}
	return false;
}


/* Records that still fit for the recording track (its current page and all available pages). */
static uint32_t room(void)
{
	uint32_t r = (uint32_t)pages_available() * TRACKLOG_PAGE_RECS;
	int i = m_recording ? track_find(m_rec_id) : -1;

	if(i >= 0 && m_tracks[i].last_page >= 0) {
		uint8_t p = (uint8_t)m_tracks[i].last_page;
		if(m_pg_state[p] == PG_USED) {
			r += TRACKLOG_PAGE_RECS - m_pg_used[p];
		}
	}

	return (r > m_q_len) ? r - m_q_len : 0;
}


static void note_record(track_t *t, const uint8_t *r)
{
	uint32_t time = get32(r);

	if(r[14] & TRACKLOG_FLAG_MARK) {
		if((r[14] & 0x03) == TRACKLOG_MARK_START && t->start_time == 0) {
			t->start_time = time;
		}
		return;
	}

	float lat = (float)((int32_t)get32(r + 4) * 1e-7);
	float lon = (float)((int32_t)get32(r + 8) * 1e-7);

	if(t->points == 0) {
		t->t0 = time;
	}
	t->t1 = time;
	t->points++;

	if(t->has_last) {
		t->dist += distance_m(t->last_lat, t->last_lon, lat, lon);
	}
	t->has_last = true;
	t->last_lat = lat;
	t->last_lon = lon;
}


/* ---------------------------------------------------------------- queue */

static bool enqueue(const uint8_t *r, uint32_t id)
{
	if(m_q_len >= QUEUE_LEN) {
		return false;
	}

	qrec_t *q = &m_queue[(m_q_head + m_q_len) % QUEUE_LEN];
	memcpy(q->rec, r, TRACKLOG_REC_LEN);
	q->id = id;
	m_q_len++;
	return true;
}


static void pop(void)
{
	m_q_head = (uint8_t)((m_q_head + 1) % QUEUE_LEN);
	m_q_len--;
	m_tries = 0;
}


/* Drop the waiting records of a track (all tracks: id 0), except the one being written now. */
static void drop_queued(uint32_t id)
{
	bool keep_head = m_busy && (m_op == OP_WRITE || m_op == OP_HEADER);
	qrec_t keep[QUEUE_LEN];
	uint8_t n = 0;

	for(uint8_t k = 0; k < m_q_len; k++) {
		const qrec_t *q = &m_queue[(m_q_head + k) % QUEUE_LEN];
		if((k == 0 && keep_head) || (id != 0 && q->id != id)) {
			keep[n++] = *q;
		}
	}

	// the record being written stays where it is
	if(keep_head) {
		for(uint8_t k = 1; k < n; k++) {
			m_queue[(m_q_head + k) % QUEUE_LEN] = keep[k];
		}
	} else {
		m_q_head = 0;
		for(uint8_t k = 0; k < n; k++) {
			m_queue[k] = keep[k];
		}
	}
	m_q_len = n;
}


static void finish_record(uint8_t *r, uint32_t time, int32_t lat, int32_t lon, int16_t alt, uint8_t flags)
{
	put32(r, time);
	put32(r + 4, (uint32_t)lat);
	put32(r + 8, (uint32_t)lon);
	put16(r + 12, (uint16_t)alt);
	r[14] = flags;
	r[15] = crc8(r, TRACKLOG_REC_LEN - 1);
}


static void enqueue_marker(uint32_t id, uint32_t now, uint8_t mark)
{
	uint8_t r[TRACKLOG_REC_LEN];
	finish_record(r, now, 0, 0, 0, TRACKLOG_FLAG_MARK | mark);
	(void)enqueue(r, id);
}


/* ---------------------------------------------------------------- start */

void tracklog_init(const tracklog_flash_t *flash)
{
	m_flash = flash;
	m_n_tracks = 0;
	m_next_id = 1;
	m_alloc_hint = 0;
	m_recording = false;
	m_rec_id = 0;
	m_busy = false;
	m_op = OP_NONE;
	m_tries = 0;
	m_done = false;
	m_q_head = 0;
	m_q_len = 0;
	m_have_last = false;
	m_last_fix_t = 0;
	m_next_flags = 0;

	// pages: erased, with a header of this format, or anything else
	for(uint8_t p = 0; p < TRACKLOG_PAGES; p++) {
		const uint8_t *h = slot_ptr(p, 0);
		m_pg_id[p] = 0;
		m_pg_seq[p] = SEQ_NONE;
		m_pg_used[p] = 0;

		if(erased(h, TRACKLOG_PAGE_SIZE)) {
			m_pg_state[p] = PG_FREE;
		} else if(get32(h) == TRACKLOG_MAGIC && get16(h + 10) == TRACKLOG_VERSION && get32(h + 4) != 0
				&& get32(h + 12) == header_check(get32(h + 4), get16(h + 8))) {
			m_pg_state[p] = PG_USED;
			m_pg_id[p] = get32(h + 4);
			m_pg_seq[p] = get16(h + 8);
			uint16_t s = 1;
			while(s <= TRACKLOG_PAGE_RECS && !erased(slot_ptr(p, s), TRACKLOG_REC_LEN)) {
				s++;
			}
			m_pg_used[p] = (uint16_t)(s - 1);
		} else {
			m_pg_state[p] = PG_DIRTY;
		}
	}

	for(uint8_t p = 0; p < TRACKLOG_PAGES; p++) {
		if(m_pg_state[p] == PG_USED && track_find(m_pg_id[p]) < 0) {
			(void)track_add(m_pg_id[p]);
		}
	}

	// statistics; a track without its first page lost it while being deleted: delete the rest
	uint8_t last_mark = 0;
	for(int i = 0; i < m_n_tracks; i++) {
		track_t *t = &m_tracks[i];
		uint8_t pg[TRACKLOG_PAGES];
		uint8_t n = pages_of(t->id, pg);

		if(n == 0 || m_pg_seq[pg[0]] != 0) {
			for(uint8_t k = 0; k < n; k++) {
				m_pg_state[pg[k]] = PG_ERASE;
			}
			track_remove((uint8_t)i);
			i--;
			continue;
		}

		uint8_t mark = 0;
		for(uint8_t k = 0; k < n; k++) {
			for(uint16_t s = 1; s <= m_pg_used[pg[k]]; s++) {
				const uint8_t *r = slot_ptr(pg[k], s);
				if(!record_valid(r)) {
					continue; // cut off by a power loss
				}
				if(r[14] & TRACKLOG_FLAG_MARK) {
					mark = r[14] & 0x03;
				}
				note_record(t, r);
			}
		}
		t->last_page = pg[n - 1];
		t->last_seq = m_pg_seq[pg[n - 1]];
		last_mark = mark;

		if(t->id >= m_next_id) {
			m_next_id = t->id + 1;
		}
	}

	if(m_n_tracks > 0) {
		track_t *t = &m_tracks[m_n_tracks - 1];
		m_alloc_hint = (uint8_t)((t->last_page + 1) % TRACKLOG_PAGES);

		// a reset during a recording: it continues, with a new segment
		if(last_mark == TRACKLOG_MARK_START) {
			m_recording = true;
			m_rec_id = t->id;
			if(room() >= 2) {
				m_next_flags = TRACKLOG_FLAG_NEW_SEGMENT;
			} else {
				m_recording = false;
			}
		}
	}
}


/* ---------------------------------------------------------------- commands */

ret_code_t tracklog_start(uint32_t now)
{
	if(!m_flash) {
		return NRF_ERROR_INVALID_STATE;
	}

	if(m_recording) {
		return NRF_SUCCESS;
	}

	if(pages_available() == 0 || m_n_tracks >= TRACKLOG_MAX_TRACKS || m_q_len >= QUEUE_LEN) {
		return NRF_ERROR_NO_MEM;
	}

	track_t *t = track_add(m_next_id++);
	t->start_time = now;
	enqueue_marker(t->id, now, TRACKLOG_MARK_START);

	m_recording = true;
	m_rec_id = t->id;
	m_next_flags = TRACKLOG_FLAG_NEW_TRACK;
	m_have_last = false;
	m_last_fix_t = 0;
	return NRF_SUCCESS;
}


ret_code_t tracklog_stop(uint32_t now)
{
	if(m_recording) {
		m_recording = false;
		enqueue_marker(m_rec_id, now, TRACKLOG_MARK_STOP); // a slot is always kept free for it
	}
	return NRF_SUCCESS;
}


ret_code_t tracklog_delete_track(uint32_t id)
{
	int i = track_find(id);
	if(!m_flash || i < 0) {
		return NRF_ERROR_NOT_FOUND;
	}

	if(m_recording && m_rec_id == id) {
		m_recording = false;
	}

	drop_queued(id);
	for(uint8_t p = 0; p < TRACKLOG_PAGES; p++) {
		if(m_pg_state[p] == PG_USED && m_pg_id[p] == id) {
			m_pg_state[p] = PG_ERASE; // the first page (number 0) goes first, see pick_erase()
		}
	}
	track_remove((uint8_t)i);
	return NRF_SUCCESS;
}


ret_code_t tracklog_delete(void)
{
	if(!m_flash) {
		return NRF_ERROR_INVALID_STATE;
	}

	m_recording = false;
	drop_queued(0);
	for(uint8_t p = 0; p < TRACKLOG_PAGES; p++) {
		if(m_pg_state[p] != PG_FREE) {
			m_pg_state[p] = PG_ERASE;
		}
	}
	m_n_tracks = 0;
	return NRF_SUCCESS;
}


void tracklog_fix(const tracklog_fix_t *fix)
{
	if(!m_recording || !fix->valid || fix->time == 0) {
		return;
	}

	uint32_t t = fix->time;

	// long without a fix (tunnel, GNSS restart): the next point starts a new segment
	if(m_last_fix_t != 0 && t > m_last_fix_t + TRACKLOG_GAP_S) {
		m_next_flags |= TRACKLOG_FLAG_NEW_SEGMENT;
	}
	m_last_fix_t = t;

	if(m_have_last && t >= m_last_t) {
		if(t - m_last_t < TRACKLOG_INTERVAL_S) {
			return;
		}
		if(distance_m(m_last_lat, m_last_lon, fix->lat, fix->lon) < (float)TRACKLOG_MIN_DIST_M) {
			return; // standing
		}
	}

	if(room() < 2) {
		// full: the recording ends, the stop marker takes the last slot
		tracklog_stop(t);
		return;
	}

	float alt = fix->alt;
	if(alt > 32767.0f) {
		alt = 32767.0f;
	} else if(alt < -32768.0f) {
		alt = -32768.0f;
	}

	uint8_t r[TRACKLOG_REC_LEN];
	finish_record(r, t,
			(int32_t)lround((double)fix->lat * 1e7),
			(int32_t)lround((double)fix->lon * 1e7),
			(int16_t)lroundf(alt),
			m_next_flags);

	if(!enqueue(r, m_rec_id)) {
		return; // the flash is slow: this point is skipped, the flags stay for the next one
	}

	m_next_flags = 0;
	m_have_last = true;
	m_last_t = t;
	m_last_lat = fix->lat;
	m_last_lon = fix->lon;
}


/* ---------------------------------------------------------------- flash operations */

static int pick_free(void)
{
	for(uint8_t k = 0; k < TRACKLOG_PAGES; k++) {
		uint8_t p = (uint8_t)((m_alloc_hint + k) % TRACKLOG_PAGES);
		if(m_pg_state[p] == PG_FREE) {
			return p;
		}
	}
	return -1;
}


/* The first page of a deleted track first: once it is gone, the track is gone. */
static int pick_erase(void)
{
	int any = -1;
	for(uint8_t p = 0; p < TRACKLOG_PAGES; p++) {
		if(m_pg_state[p] == PG_ERASE) {
			if(m_pg_seq[p] == 0) {
				return p;
			}
			if(any < 0) {
				any = p;
			}
		}
	}
	return any;
}


static void finish(bool ok)
{
	uint8_t p = m_op_page;
	m_busy = false;

	switch(m_op) {
		case OP_ERASE:
			if(ok) {
				m_pg_state[p] = PG_FREE;
				m_pg_id[p] = 0;
				m_pg_seq[p] = SEQ_NONE;
				m_pg_used[p] = 0;
				m_tries = 0;
			} else if(++m_tries >= MAX_TRIES) {
				m_pg_state[p] = PG_DIRTY; // erased again when a page is needed
				m_pg_seq[p] = SEQ_NONE;
				m_tries = 0;
			}
			break;

		case OP_HEADER:
			if(ok) {
				int i = track_find(m_hdr_id);
				m_pg_state[p] = (i >= 0) ? PG_USED : PG_ERASE; // the track was deleted meanwhile
				m_pg_id[p] = m_hdr_id;
				m_pg_seq[p] = m_hdr_seq;
				m_pg_used[p] = 0;
				if(i >= 0) {
					m_tracks[i].last_page = (int16_t)p;
					m_tracks[i].last_seq = m_hdr_seq;
				}
				m_alloc_hint = (uint8_t)((p + 1) % TRACKLOG_PAGES);
				m_tries = 0;
			} else if(!erased(slot_ptr(p, 0), TRACKLOG_PAGE_SIZE) || ++m_tries >= MAX_TRIES) {
				m_pg_state[p] = PG_DIRTY; // half written: erased before use
				m_tries = 0;
			}
			break;

		case OP_WRITE:
			if(m_pg_state[p] != PG_USED || m_q_len == 0) {
				if(m_q_len) {
					pop(); // its track was deleted meanwhile
				}
				break;
			}

			if(ok) {
				const qrec_t *q = &m_queue[m_q_head];
				int i = track_find(q->id);
				m_pg_used[p]++;
				if(i >= 0) {
					note_record(&m_tracks[i], (const uint8_t *)q->rec);
				}
				pop();
			} else {
				// a slot left erased is used again (no holes); a partly written one is skipped.
				// The record is tried again, at most MAX_TRIES times.
				if(!erased(slot_ptr(p, (uint16_t)(m_pg_used[p] + 1)), TRACKLOG_REC_LEN)) {
					m_pg_used[p]++;
				}
				if(++m_tries >= MAX_TRIES) {
					pop();
				}
			}
			break;

		default:
			break;
	}

	m_op = OP_NONE;
}


static bool start_erase(int p)
{
	if(p < 0 || m_flash->erase((uint8_t)p) != NRF_SUCCESS) {
		return false;
	}
	m_busy = true;
	m_op = OP_ERASE;
	m_op_page = (uint8_t)p;
	return true;
}


void tracklog_process(void)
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

	if(m_q_len > 0) {
		const qrec_t *q = &m_queue[m_q_head];
		int i = track_find(q->id);
		if(i < 0) {
			pop(); // its track was deleted
			return;
		}

		track_t *t = &m_tracks[i];
		int lp = t->last_page;

		if(lp >= 0 && m_pg_state[lp] == PG_USED && m_pg_id[lp] == t->id && m_pg_used[lp] < TRACKLOG_PAGE_RECS) {
			uint16_t slot = (uint16_t)(m_pg_used[lp] + 1);
			if(m_flash->write((uint32_t)lp * TRACKLOG_PAGE_SIZE + (uint32_t)slot * TRACKLOG_REC_LEN,
						q->rec, TRACKLOG_REC_LEN) == NRF_SUCCESS) {
				m_busy = true;
				m_op = OP_WRITE;
				m_op_page = (uint8_t)lp;
			}
			return;
		}

		// the track needs a new page
		int np = pick_free();
		if(np >= 0) {
			uint8_t *h = (uint8_t *)m_header;
			m_hdr_id = t->id;
			m_hdr_seq = (lp >= 0) ? (uint16_t)(t->last_seq + 1) : 0;
			put32(h, TRACKLOG_MAGIC);
			put32(h + 4, m_hdr_id);
			put16(h + 8, m_hdr_seq);
			put16(h + 10, TRACKLOG_VERSION);
			put32(h + 12, header_check(m_hdr_id, m_hdr_seq));
			// (layout: magic, id, number, version, check)
			if(m_flash->write((uint32_t)np * TRACKLOG_PAGE_SIZE, m_header, TRACKLOG_REC_LEN) == NRF_SUCCESS) {
				m_busy = true;
				m_op = OP_HEADER;
				m_op_page = (uint8_t)np;
			}
			return;
		}

		// no erased page: erase one that is not used
		for(uint8_t p = 0; p < TRACKLOG_PAGES; p++) {
			if(m_pg_state[p] == PG_DIRTY) {
				m_pg_state[p] = PG_ERASE;
				break;
			}
		}
		if(!erase_pending()) {
			// no room at all (cannot happen: room() ends the recording before)
			if(m_recording && q->id == m_rec_id) {
				m_recording = false;
			}
			pop();
			return;
		}
	}

	(void)start_erase(pick_erase());
}


void tracklog_done(bool success)
{
	m_done_ok = success;
	m_done = true;
}


bool tracklog_idle(void)
{
	return m_flash == NULL || (!m_busy && !m_done && m_q_len == 0 && !erase_pending());
}


/* ---------------------------------------------------------------- queries */

bool tracklog_is_recording(void)
{
	return m_recording;
}


uint8_t tracklog_used_percent(void)
{
	return (uint8_t)((pages_used() * 100u + TRACKLOG_PAGES - 1) / TRACKLOG_PAGES);
}


bool tracklog_is_full(void)
{
	return m_flash != NULL && !m_recording && (pages_available() == 0 || m_n_tracks >= TRACKLOG_MAX_TRACKS);
}


uint8_t tracklog_track_count(void)
{
	return m_n_tracks;
}


bool tracklog_track_info(uint8_t index, tracklog_track_t *info)
{
	if(index >= m_n_tracks) {
		return false;
	}

	const track_t *t = &m_tracks[index];
	uint8_t pg[TRACKLOG_PAGES];

	info->id = t->id;
	info->t0 = t->points ? t->t0 : t->start_time;
	info->t1 = t->points ? t->t1 : t->start_time;
	info->points = t->points;
	info->dist_m = (uint32_t)(t->dist + 0.5f);
	info->pages = pages_of(t->id, pg);
	info->recording = m_recording && m_rec_id == t->id;
	return true;
}


bool tracklog_track_info_bytes(uint8_t index, uint8_t *out)
{
	tracklog_track_t info;
	if(!tracklog_track_info(index, &info)) {
		return false;
	}

	put32(out, info.id);
	put32(out + 4, info.t0);
	put32(out + 8, info.t1);
	put32(out + 12, info.points);
	put32(out + 16, info.dist_m);
	put16(out + 20, info.pages);
	out[22] = info.recording ? 0x01 : 0x00;
	out[23] = 0;
	return true;
}


void tracklog_status(uint8_t *out, bool fix_now)
{
	uint32_t points = 0, t0 = 0, t1 = 0;
	for(uint8_t i = 0; i < m_n_tracks; i++) {
		const track_t *t = &m_tracks[i];
		points += t->points;
		if(t->points && (t0 == 0 || t->t0 < t0)) {
			t0 = t->t0;
		}
		if(t->points && t->t1 > t1) {
			t1 = t->t1;
		}
	}

	memset(out, 0, TRACKLOG_STATUS_LEN);
	out[0] = (uint8_t)((m_recording ? TRACKLOG_ST_RECORDING : 0)
			| (erase_pending() ? TRACKLOG_ST_DELETING : 0)
			| (tracklog_is_full() ? TRACKLOG_ST_FULL : 0)
			| ((m_recording && !fix_now) ? TRACKLOG_ST_NO_FIX : 0)
			| TRACKLOG_ST_READY);
	out[1] = TRACKLOG_VERSION;
	put16(out + 2, m_n_tracks);
	put16(out + 4, pages_used());
	put16(out + 6, TRACKLOG_PAGES);
	put32(out + 8, points);
	put32(out + 12, t0);
	put32(out + 16, t1);
	out[20] = TRACKLOG_INTERVAL_S;
	out[21] = TRACKLOG_MIN_DIST_M;
}


int tracklog_read(uint32_t id, uint32_t index, uint8_t *out, uint8_t max_records)
{
	if(!m_flash || track_find(id) < 0) {
		return -1;
	}

	uint8_t pg[TRACKLOG_PAGES];
	uint8_t n_pages = pages_of(id, pg);
	uint8_t n = 0;

	for(uint8_t k = 0; k < n_pages && n < max_records; k++) {
		uint16_t used = m_pg_used[pg[k]];
		if(index >= used) {
			index -= used;
			continue;
		}
		while(index < used && n < max_records) {
			memcpy(out + (uint32_t)n * TRACKLOG_REC_LEN, slot_ptr(pg[k], (uint16_t)(index + 1)), TRACKLOG_REC_LEN);
			n++;
			index++;
		}
		index = 0;
	}

	return n;
}


#ifndef TRACKLOG_HOST_TEST
#include "nrf_fstorage.h"
#include "nrf_fstorage_sd.h"

static void fs_evt_handler(nrf_fstorage_evt_t *p_evt)
{
	tracklog_done(p_evt->result == NRF_SUCCESS);
}

NRF_FSTORAGE_DEF(nrf_fstorage_t m_tracklog_fs) = {
	.evt_handler = fs_evt_handler,
	.start_addr  = TRACKLOG_START,
	.end_addr    = TRACKLOG_START + TRACKLOG_SIZE,
};

static ret_code_t nrf_write(uint32_t offset, const void *data, uint32_t len)
{
	return nrf_fstorage_write(&m_tracklog_fs, TRACKLOG_START + offset, data, len, NULL);
}

static ret_code_t nrf_erase(uint8_t page)
{
	return nrf_fstorage_erase(&m_tracklog_fs, TRACKLOG_START + (uint32_t)page * TRACKLOG_PAGE_SIZE, 1, NULL);
}

const tracklog_flash_t tracklog_nrf_flash = {
	.base  = (const uint8_t *)TRACKLOG_START,
	.write = nrf_write,
	.erase = nrf_erase,
};

ret_code_t tracklog_flash_init(void)
{
	return nrf_fstorage_init(&m_tracklog_fs, &nrf_fstorage_sd, NULL);
}
#endif
