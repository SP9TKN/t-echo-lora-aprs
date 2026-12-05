/*
 * vim: noexpandtab
 *
 * Copyright (c) 2021-2022 Thomas Kolb <cfr34k-git@tkolb.de>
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
 */

#include <stdio.h>
#include <string.h>

#include "time_base.h"

#include "wall_clock.h"

#include "aprs.h"

static uint64_t m_unix_time_ref;
static uint64_t m_time_base_ref;
static bool m_time_is_valid;

/* time zone for the local time display (APRS always uses UTC) */
static int16_t m_tz_offset_min = 0;
static uint8_t m_tz_dst_rule = WALL_CLOCK_DST_NONE;

/* Zones with common names when combined with the EU DST rule. */
typedef struct
{
	int16_t     offset_min;
	const char *name_std;
	const char *name_dst;
} named_zone_t;

static const named_zone_t NAMED_EU_ZONES[] = {
	{  60, "CET", "CEST" },
	{ 120, "EET", "EEST" },
};

/**
 * The m_unix_min_epoch defines a unix epoch, that is used to identify
 * if the current unix_epoch is valid as a timestamp for rx packets.
 *
 * It can be literally anything with a large enough offset to zero.
 * 315532800 corresponds to 1980-01-01T00:00:00Z.
*/
#define UNIX_MIN_VALID_EPOCH 315532800ULL

void wall_clock_init(void)
{
	m_unix_time_ref = 0;
	m_time_base_ref = time_base_get();
	m_time_is_valid = false;
}


uint64_t wall_clock_get_unix(void)
{
	uint64_t unix_time_now = m_unix_time_ref
		+ (time_base_get() - m_time_base_ref) / 1000;

	return unix_time_now;
}


void wall_clock_get_utc(struct tm *time)
{
	time_t unix_time = wall_clock_get_unix();

	*time = *gmtime(&unix_time);
}

bool wall_clock_is_valid(void)
{
	return m_time_is_valid;
}

void wall_clock_set_from_gnss(const nmea_datetime_t *datetime)
{
	struct tm utc;

	utc.tm_sec = datetime->time_s;
	utc.tm_min = datetime->time_m;
	utc.tm_hour = datetime->time_h;

	utc.tm_mday = datetime->date_d;
	utc.tm_mon = datetime->date_m - 1; // tm_mon expects 0 to 11
	utc.tm_year = datetime->date_y - 1900;

	time_t unix_time = mktime(&utc);

	if(unix_time >= 0) {
		m_unix_time_ref = unix_time;
		m_time_base_ref = time_base_get();
	}

	/**
	 * m_time_is_valid is set to true, when the current unix_time
	 * is greater then the min allowed unix epoche for sanity checks.
	*/
	if (unix_time > UNIX_MIN_VALID_EPOCH) {
		m_time_is_valid = true;

		aprs_rx_history_fix_timestamp(unix_time);
	}
}


void wall_clock_set_unix(uint64_t unix_time)
{
	if(unix_time <= UNIX_MIN_VALID_EPOCH) {
		return;
	}

	m_unix_time_ref = unix_time;
	m_time_base_ref = time_base_get();
	m_time_is_valid = true;

	aprs_rx_history_fix_timestamp(unix_time);
}


/* Days since 1970-01-01 of a date in the proleptic Gregorian calendar
 * (algorithm by Howard Hinnant, "chrono-compatible low-level date algorithms"). */
static int32_t days_from_civil(int32_t y, uint32_t m, uint32_t d)
{
	y -= (m <= 2) ? 1 : 0;
	const int32_t era = (y >= 0 ? y : y - 399) / 400;
	const uint32_t yoe = (uint32_t)(y - era * 400);
	const uint32_t doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
	const uint32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + (int32_t)doe - 719468;
}


/* UNIX time of 01:00 UTC on the last Sunday of a month that has 31 days. */
static int64_t last_sunday_0100_utc(int32_t year, uint32_t month)
{
	int32_t days = days_from_civil(year, month, 31);
	int32_t weekday = ((days % 7) + 7 + 4) % 7; // 1970-01-01 was a Thursday; 0 = Sunday

	return (int64_t)(days - weekday) * 86400 + 3600;
}


bool wall_clock_eu_dst_active(uint64_t unix_time)
{
	time_t t = (time_t)unix_time;
	struct tm utc = *gmtime(&t);
	int32_t year = utc.tm_year + 1900;

	int64_t now = (int64_t)unix_time;

	return (now >= last_sunday_0100_utc(year, 3)) && (now < last_sunday_0100_utc(year, 10));
}


static const named_zone_t* find_named_zone(int16_t offset_min, uint8_t dst_rule)
{
	if(dst_rule != WALL_CLOCK_DST_EU) {
		return NULL;
	}

	for(size_t i = 0; i < sizeof(NAMED_EU_ZONES) / sizeof(NAMED_EU_ZONES[0]); i++) {
		if(NAMED_EU_ZONES[i].offset_min == offset_min) {
			return &NAMED_EU_ZONES[i];
		}
	}

	return NULL;
}


static void format_utc_offset(int32_t offset_min, char *buf, size_t buf_size)
{
	if(offset_min == 0) {
		snprintf(buf, buf_size, "UTC");
		return;
	}

	char sign = (offset_min < 0) ? '-' : '+';
	int32_t abs_min = (offset_min < 0) ? -offset_min : offset_min;

	if(abs_min % 60) {
		snprintf(buf, buf_size, "UTC%c%ld:%02ld", sign, (long)(abs_min / 60), (long)(abs_min % 60));
	} else {
		snprintf(buf, buf_size, "UTC%c%ld", sign, (long)(abs_min / 60));
	}
}


bool wall_clock_set_timezone(int16_t offset_min, uint8_t dst_rule)
{
	if(offset_min < WALL_CLOCK_TZ_OFFSET_MIN || offset_min > WALL_CLOCK_TZ_OFFSET_MAX
			|| dst_rule >= WALL_CLOCK_DST_NUM_RULES) {
		return false;
	}

	m_tz_offset_min = offset_min;
	m_tz_dst_rule = dst_rule;
	return true;
}


void wall_clock_get_timezone(int16_t *offset_min, uint8_t *dst_rule)
{
	*offset_min = m_tz_offset_min;
	*dst_rule = m_tz_dst_rule;
}


bool wall_clock_set_timezone_setting(const uint8_t *data, size_t len)
{
	if(len != WALL_CLOCK_TZ_SETTING_LEN) {
		return false;
	}

	int16_t offset_min = (int16_t)((uint16_t)data[0] | ((uint16_t)data[1] << 8));

	return wall_clock_set_timezone(offset_min, data[2]);
}


void wall_clock_encode_timezone_setting(int16_t offset_min, uint8_t dst_rule, uint8_t *data)
{
	data[0] = (uint8_t)((uint16_t)offset_min & 0xFF);
	data[1] = (uint8_t)((uint16_t)offset_min >> 8);
	data[2] = dst_rule;
	data[3] = 0;
}


void wall_clock_get_local(struct tm *time, char *label, size_t label_size)
{
	wall_clock_unix_to_local(wall_clock_get_unix(), time, label, label_size);
}


void wall_clock_unix_to_local(uint64_t unix_time, struct tm *time, char *label, size_t label_size)
{
	uint64_t unix_now = unix_time;

	bool dst = (m_tz_dst_rule == WALL_CLOCK_DST_EU) && wall_clock_eu_dst_active(unix_now);
	int32_t offset_min = (int32_t)m_tz_offset_min + (dst ? 60 : 0);

	int64_t local = (int64_t)unix_now + (int64_t)offset_min * 60;
	if(local < 0) {
		local = 0; // clock not set yet and negative offset
	}

	time_t local_t = (time_t)local;
	*time = *gmtime(&local_t);

	if(label && label_size) {
		const named_zone_t *zone = find_named_zone(m_tz_offset_min, m_tz_dst_rule);

		if(zone) {
			snprintf(label, label_size, "%s", dst ? zone->name_dst : zone->name_std);
		} else {
			format_utc_offset(offset_min, label, label_size);
		}
	}
}


void wall_clock_format_timezone(int16_t offset_min, uint8_t dst_rule, char *buf, size_t buf_size)
{
	if(!buf || !buf_size) {
		return;
	}

	const named_zone_t *zone = find_named_zone(offset_min, dst_rule);

	if(zone) {
		snprintf(buf, buf_size, "%s/%s", zone->name_std, zone->name_dst);
		return;
	}

	format_utc_offset(offset_min, buf, buf_size);

	if(dst_rule == WALL_CLOCK_DST_EU) {
		size_t used = strlen(buf);
		if(used + 1 < buf_size) {
			snprintf(buf + used, buf_size - used, " DST");
		}
	}
}
