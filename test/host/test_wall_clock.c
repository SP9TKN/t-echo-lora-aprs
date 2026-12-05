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
 * Host test of the time zone part of src/wall_clock.c. The output is checked
 * by check_wall_clock.py against the IANA time zone database (Python zoneinfo).
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "wall_clock.h"

static uint64_t g_now_ms = 0;
uint64_t time_base_get(void) { return g_now_ms; }
void aprs_rx_history_fix_timestamp(uint64_t unix_time) { (void)unix_time; }

static int64_t days_ref(int y, int m, int d) // simple independent day count for test timestamps
{
	static const int cum[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
	int64_t days = 0;
	for(int yy = 1970; yy < y; yy++) {
		days += ((yy % 4 == 0 && yy % 100 != 0) || yy % 400 == 0) ? 366 : 365;
	}
	days += cum[m - 1] + d - 1;
	if(m > 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) days++;
	return days;
}

static void emit(const char *zone, uint64_t t)
{
	struct tm lt;
	char label[12];
	g_now_ms = t * 1000ULL;
	wall_clock_get_local(&lt, label, sizeof(label));
	printf("Z,%s,%llu,%04d-%02d-%02d %02d:%02d:%02d,%s\n", zone, (unsigned long long)t,
			lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday, lt.tm_hour, lt.tm_min, lt.tm_sec, label);
}

static void sweep(const char *zone, int16_t off, uint8_t rule, int y0, int y1)
{
	if(!wall_clock_set_timezone(off, rule)) { printf("E,set failed %s\n", zone); return; }
	for(int y = y0; y <= y1; y++) {
		// dense around the transitions: 20 Mar..5 Apr and 20 Oct..5 Nov every 15 min
		uint64_t a = (uint64_t)days_ref(y, 3, 20) * 86400, b = (uint64_t)days_ref(y, 4, 5) * 86400;
		for(uint64_t t = a; t < b; t += 900) emit(zone, t);
		a = (uint64_t)days_ref(y, 10, 20) * 86400; b = (uint64_t)days_ref(y, 11, 5) * 86400;
		for(uint64_t t = a; t < b; t += 900) emit(zone, t);
		// whole year every 3 h + 7 s (odd seconds also checked)
		a = (uint64_t)days_ref(y, 1, 1) * 86400; b = (uint64_t)days_ref(y + 1, 1, 1) * 86400;
		for(uint64_t t = a + 7; t < b; t += 10800) emit(zone, t);
	}
}

static void fmt(int16_t off, uint8_t rule)
{
	char buf[32];
	wall_clock_format_timezone(off, rule, buf, sizeof(buf));
	printf("F,%d,%u,%s\n", off, rule, buf);
}

static void val(const char *name, const uint8_t *d, size_t len)
{
	int16_t o0, o1; uint8_t r0, r1;
	wall_clock_get_timezone(&o0, &r0);
	bool ok = wall_clock_set_timezone_setting(d, len);
	wall_clock_get_timezone(&o1, &r1);
	printf("V,%s,%d,%d,%u\n", name, ok, o1, r1);
	if(!ok && (o0 != o1 || r0 != r1)) printf("E,invalid setting changed the zone: %s\n", name);
}

int main(void)
{
	wall_clock_init(); // reference time base = 0

	// default must be UTC
	{
		int16_t o; uint8_t r;
		wall_clock_get_timezone(&o, &r);
		printf("D,%d,%u\n", o, r);
	}

	sweep("CET-EU", 60, WALL_CLOCK_DST_EU, 2020, 2040);
	sweep("EET-EU", 120, WALL_CLOCK_DST_EU, 2024, 2030);
	sweep("UTC-EU", 0, WALL_CLOCK_DST_EU, 2024, 2030);
	sweep("UTC+1", 60, WALL_CLOCK_DST_NONE, 2025, 2027);
	sweep("UTC+2", 120, WALL_CLOCK_DST_NONE, 2025, 2027);
	sweep("UTC", 0, WALL_CLOCK_DST_NONE, 2025, 2027);
	sweep("UTC+5:30", 330, WALL_CLOCK_DST_NONE, 2026, 2026);
	sweep("UTC-3:30", -210, WALL_CLOCK_DST_NONE, 2026, 2026);
	sweep("UTC-12", -720, WALL_CLOCK_DST_NONE, 2026, 2026);
	sweep("UTC+14", 840, WALL_CLOCK_DST_NONE, 2026, 2026);

	// clock not set yet (t ~ 0) with a negative offset: must not underflow
	wall_clock_set_timezone(-300, WALL_CLOCK_DST_NONE);
	emit("EARLY", 5);

	fmt(60, 1); fmt(120, 1); fmt(0, 0); fmt(60, 0); fmt(120, 0); fmt(330, 0); fmt(-210, 0);
	fmt(0, 1); fmt(-300, 1); fmt(840, 0); fmt(-720, 0); fmt(45, 0);
	{
		char small[4];
		memset(small, 'x', sizeof(small));
		wall_clock_format_timezone(60, 1, small, sizeof(small));
		printf("S,%s,%d\n", small, (int)strlen(small));
		char tiny[1] = { 'x' };
		wall_clock_format_timezone(330, 0, tiny, sizeof(tiny));
		printf("T,%d\n", (int)tiny[0]);
	}

	// setting decode / validation
	wall_clock_set_timezone(60, 1);
	uint8_t d[8];
	wall_clock_encode_timezone_setting(-210, 0, d); val("enc_-210", d, 4);
	wall_clock_encode_timezone_setting(60, 1, d); val("enc_60_eu", d, 4);
	val("len3", d, 3);
	val("len5", d, 5);
	wall_clock_encode_timezone_setting(841, 0, d); val("off841", d, 4);
	wall_clock_encode_timezone_setting(-721, 0, d); val("off-721", d, 4);
	wall_clock_encode_timezone_setting(840, 0, d); val("off840", d, 4);
	wall_clock_encode_timezone_setting(-720, 0, d); val("off-720", d, 4);
	wall_clock_encode_timezone_setting(60, 2, d); val("rule2", d, 4);
	d[0] = 0x3C; d[1] = 0x00; d[2] = 1; d[3] = 0xAA; val("reserved_ignored", d, 4);
	printf("B,%02x%02x%02x%02x\n", d[0], d[1], d[2], d[3]);
	wall_clock_encode_timezone_setting(-210, 0, d);
	printf("B,%02x%02x%02x%02x\n", d[0], d[1], d[2], d[3]);
	return 0;
}
