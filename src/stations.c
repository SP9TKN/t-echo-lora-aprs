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
 * Heard stations and the ring configuration of the "Circles" screen. See stations.h.
 */

#include <string.h>
#include <strings.h>

#include "stations.h"

static station_t m_stations[STATIONS_MAX];  // index 0 = heard most recently
static uint8_t   m_count = 0;

static circles_config_t m_circles = {
	.n_rings     = 1,
	.max_age_min = 60,
	.radius_100m = {250, 0, 0, 0},  // 25 km
};


static void copy_text(char *dst, size_t len, const char *src)
{
	if(!src) {
		dst[0] = '\0';
		return;
	}
	strncpy(dst, src, len - 1);
	dst[len - 1] = '\0';
}


void stations_heard(const stations_rx_t *rx, uint64_t now_ms)
{
	const char *call = rx->call;
	if(!call || !call[0]) {
		return;
	}

	// position of the old entry of this station, or the last slot
	uint8_t pos = m_count;
	for(uint8_t i = 0; i < m_count; i++) {
		if(strcasecmp(m_stations[i].call, call) == 0) {
			pos = i;
			break;
		}
	}

	station_t old;
	bool known = (pos < m_count);
	if(known) {
		old = m_stations[pos];
	} else {
		memset(&old, 0, sizeof(old));
		if(m_count < STATIONS_MAX) {
			m_count++;
		} else {
			pos = STATIONS_MAX - 1; // drop the station heard longest ago
		}
	}

	// move the newer entries one down and put this station on top
	memmove(&m_stations[1], &m_stations[0], pos * sizeof(station_t));

	station_t *s = &m_stations[0];
	*s = old;
	copy_text(s->call, STATIONS_CALL_LEN, call);
	if(rx->has_pos) {
		s->has_pos = true;
		s->lat = rx->lat;
		s->lon = rx->lon;
		s->alt = rx->alt;
		s->table = rx->table;
		s->symbol = rx->symbol;
	}
	s->heard_ms = now_ms;
	s->heard_unix = rx->unix_time;
	if(s->frames < 0xFFFF) {
		s->frames++;
	}
	s->rssi = rx->rssi;
	s->snr = rx->snr;
	copy_text(s->via, STATIONS_VIA_LEN, rx->via);
	copy_text(s->comment, STATIONS_COMMENT_LEN, rx->comment);
}


void stations_update(const char *call, float lat, float lon, uint64_t now_ms)
{
	stations_rx_t rx = {
		.call = call, .has_pos = true, .lat = lat, .lon = lon, .alt = 0.0f,
		.unix_time = 0, .rssi = 0.0f, .snr = 0.0f, .table = '/', .symbol = '.',
		.via = "", .comment = "",
	};
	stations_heard(&rx, now_ms);
}


uint8_t stations_count(void)
{
	return m_count;
}


const station_t *stations_get(uint8_t index)
{
	return (index < m_count) ? &m_stations[index] : NULL;
}


void stations_clear(void)
{
	m_count = 0;
}


static uint16_t get_u16(const uint8_t *p)
{
	return (uint16_t)(p[0] | (p[1] << 8));
}


bool circles_set_setting(const uint8_t *data, size_t len)
{
	if(len != CIRCLES_SETTING_LEN) {
		return false;
	}

	circles_config_t c;
	c.n_rings = data[0];
	c.max_age_min = get_u16(data + 2);

	if(c.n_rings < 1 || c.n_rings > CIRCLES_MAX_RINGS) {
		return false;
	}

	uint16_t prev = 0;
	for(uint8_t i = 0; i < CIRCLES_MAX_RINGS; i++) {
		c.radius_100m[i] = get_u16(data + 4 + 2 * i);

		if(i < c.n_rings) {
			if(c.radius_100m[i] < CIRCLES_RADIUS_MIN || c.radius_100m[i] > CIRCLES_RADIUS_MAX
					|| c.radius_100m[i] <= prev) {
				return false;
			}
			prev = c.radius_100m[i];
		} else if(c.radius_100m[i] != 0) {
			return false;
		}
	}

	m_circles = c;
	return true;
}


const circles_config_t *circles_get(void)
{
	return &m_circles;
}
