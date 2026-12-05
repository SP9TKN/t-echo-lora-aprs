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
 * Host test of src/wx_calib.c (BME280 correction table and heating model).
 * Prints JSON lines; check_wx_calib.py compares them with an independent
 * float64 reference and writes test vectors for the web configurator
 * (check_page_math.js). The table is an example, not a real calibration.
 */

#include <stdio.h>
#include <string.h>
#include "wx_calib.h"

uint64_t wx_calib_test_now_ms = 0;

// example table [0.01 degC, 0.01 degC, 0.01 %rH, Pa]: raw T, dT, dRH, dP
static const int16_t TAB[4][4] = {
	{-1500, -350,  200, 50},
	{    0, -420,  100, 40},
	{ 1250, -510,    0, 30},
	{ 3000, -680, -150, 10},
};

static size_t build(uint8_t *buf, uint8_t version, uint8_t flags, uint8_t tau, int n, const int16_t pts[][4])
{
	buf[0] = version; buf[1] = flags; buf[2] = (uint8_t)n; buf[3] = tau;
	for(int i = 0; i < n; i++) {
		for(int k = 0; k < 4; k++) {
			uint16_t v = (uint16_t)pts[i][k];
			buf[4 + i * 8 + k * 2] = v & 0xFF;
			buf[4 + i * 8 + k * 2 + 1] = v >> 8;
		}
	}
	return 4 + (size_t)n * 8;
}

static void set(const char *name, uint8_t flags, uint8_t tau, int n, const int16_t pts[][4])
{
	uint8_t buf[WX_CALIB_MAX_LEN + 8];
	size_t len = build(buf, WX_CALIB_VERSION, flags, tau, n, pts);
	ret_code_t code = wx_calib_set(buf, len); // first: the order of printf arguments is unspecified
	printf("{\"set\":\"%s\",\"code\":%lu,\"active\":%d}\n", name, (unsigned long)code, wx_calib_is_active());
}

static void check(const char *name, const uint8_t *buf, size_t len)
{
	printf("{\"check\":\"%s\",\"code\":%lu}\n", name, (unsigned long)wx_calib_check(buf, len));
}

// corrections on a grid of raw values; "table"/"flags" tell the checker what is active
static void grid(const char *name, const char *table, int flags, float level)
{
	static const float T[] = {-30.0f, -15.0f, -7.5f, 0.0f, 6.25f, 12.5f, 20.0f, 30.0f, 45.0f};
	static const float H[] = {20.0f, 55.0f, 95.0f};
	for(size_t i = 0; i < sizeof(T) / sizeof(T[0]); i++) {
		for(size_t j = 0; j < sizeof(H) / sizeof(H[0]); j++) {
			float t, rh, p;
			wx_calib_apply_level(level, T[i], H[j], 990.0f, &t, &rh, &p);
			printf("{\"case\":\"%s\",\"table\":\"%s\",\"flags\":%d,\"level\":%.4f,\"t_raw\":%.4f,\"rh_raw\":%.4f,\"p_raw\":990.0,"
					"\"t\":%.6f,\"rh\":%.6f,\"p\":%.6f}\n", name, table, flags, level, T[i], H[j], t, rh, p);
		}
	}
}

static void lvl(const char *name, uint64_t t)
{
	printf("{\"dyn\":\"%s\",\"t\":%llu,\"level\":%.7f,\"heating\":%d}\n", name, (unsigned long long)t,
			wx_calib_heat_level(t), wx_calib_is_heating());
}

int main(void)
{
	const uint8_t EN = WX_CALIB_FLAG_ENABLED, DEW = WX_CALIB_FLAG_DEWPOINT, HEAT = WX_CALIB_FLAG_HEATING;
	uint8_t buf[WX_CALIB_MAX_LEN + 8];
	size_t len;

	// nothing loaded
	grid("none", "empty", 0, 0.0f);

	// corrections with and without dew point, single row, disabled, empty
	set("dew", EN | DEW, 0, 4, TAB);
	grid("dew", "tab4", EN | DEW, 0.0f);
	{
		static const int16_t BAD[2][4] = {{1000, 0, 0, 0}, {500, 0, 0, 0}}; // not sorted
		set("invalid_keeps_old", EN | DEW, 0, 2, BAD);
		grid("dew_after_invalid", "tab4", EN | DEW, 0.0f);
	}
	set("plain", EN, 0, 4, TAB);
	grid("plain", "tab4", EN, 0.0f);
	set("single", EN | DEW, 0, 1, &TAB[1]);
	grid("single", "single", EN | DEW, 0.0f);
	set("disabled", DEW, 0, 4, TAB);
	grid("disabled", "tab4", DEW, 0.0f);
	set("empty", EN | DEW, 0, 0, TAB);
	grid("empty", "empty", EN | DEW, 0.0f);

	// heating model: T and RH offsets scaled by the warm-up level (clamped to 0..1), pressure always
	set("heat", EN | DEW | HEAT, 20, 4, TAB);
	static const float L[] = {0.0f, 0.37f, 1.0f, 1.5f, -0.2f};
	for(size_t j = 0; j < sizeof(L) / sizeof(L[0]); j++) {
		grid("heat", "tab4", EN | DEW | HEAT, L[j]);
	}

	// validation of serialized tables
	len = build(buf, 1, EN, 0, 4, TAB);
	check("ok", buf, len);
	memset(buf + len, 0, 3);
	check("ok_padded3", buf, len + 3);
	check("too_long", buf, len + 4);
	check("too_short", buf, len - 1);
	check("header_only_short", buf, 3);
	len = build(buf, 2, EN, 0, 4, TAB);
	check("bad_version", buf, len);
	{
		int16_t many[17][4];
		for(int i = 0; i < 17; i++) { many[i][0] = (int16_t)(-3000 + i * 300); many[i][1] = -100; many[i][2] = 0; many[i][3] = 0; }
		len = build(buf, 1, EN, 0, 16, many);
		check("max16", buf, len);
		buf[2] = 17;
		check("too_many17", buf, len + 8);
	}
	{
		static const int16_t EQ[2][4]    = {{1000, 0, 0, 0}, {1000, 0, 0, 0}};
		static const int16_t DT[1][4]    = {{1000, 5001, 0, 0}};
		static const int16_t COLD[1][4]  = {{-6001, 0, 0, 0}};
		static const int16_t DP[1][4]    = {{1000, 0, 0, 10001}};
		static const int16_t LIM[2][4]   = {{-6000, -5000, -5000, -10000}, {9000, 5000, 5000, 10000}};
		len = build(buf, 1, EN, 0, 2, EQ);   check("equal_t", buf, len);
		len = build(buf, 1, EN, 0, 1, DT);   check("dt_too_big", buf, len);
		len = build(buf, 1, EN, 0, 1, COLD); check("t_too_cold", buf, len);
		len = build(buf, 1, EN, 0, 1, DP);   check("dp_too_big", buf, len);
		len = build(buf, 1, EN, 0, 2, LIM);  check("limits_ok", buf, len);
	}

	// warm-up dynamics, tau = 20 min
	set("heat_dyn", EN | DEW | HEAT, 20, 4, TAB);
	lvl("cold_start", 0);
	wx_calib_set_heating(true, 1000);                 // tracker on at t = 1 s
	lvl("on_0", 1000);
	lvl("on_1tau", 1000 + 1200000);                   // 1 - e^-1
	lvl("on_3tau", 1000 + 3600000);                   // 1 - e^-3
	wx_calib_set_heating(true, 2000000);              // repeated "on" changes nothing
	lvl("on_repeat_3tau", 1000 + 3600000);
	wx_calib_set_heating(false, 1000 + 2400000);      // off after 2 tau
	lvl("off_0", 1000 + 2400000);                     // 1 - e^-2
	lvl("off_1tau", 1000 + 3600000);                  // (1 - e^-2) * e^-1
	lvl("before_anchor", 500);                        // earlier than the anchor: no change
	// tau change while cooling: continuous, then the new tau applies
	wx_calib_test_now_ms = 1000 + 3600000;
	len = build(buf, 1, EN | DEW | HEAT, 10, 4, TAB);
	wx_calib_set(buf, len);
	lvl("tau10_at_change", 1000 + 3600000);
	lvl("tau10_plus_10min", 1000 + 3600000 + 600000);
	// tau 0 = default 20 min
	wx_calib_set_heating(true, 10000000);
	wx_calib_test_now_ms = 10000000;
	len = build(buf, 1, EN | DEW | HEAT, 0, 4, TAB);
	wx_calib_set(buf, len);
	lvl("tau0_at_change", 10000000);
	lvl("tau0_plus_20min", 10000000 + 1200000);
	// wx_calib_apply() uses the current level
	{
		float t, rh, p, t2, rh2, p2;
		wx_calib_test_now_ms = 10000000 + 1200000;
		wx_calib_apply(11.32f, 60.0f, 985.0f, &t, &rh, &p);
		wx_calib_apply_level(wx_calib_heat_level(wx_calib_test_now_ms), 11.32f, 60.0f, 985.0f, &t2, &rh2, &p2);
		printf("{\"same\":\"apply_uses_clock\",\"ok\":%d}\n", t == t2 && rh == rh2 && p == p2);
	}
	return 0;
}
