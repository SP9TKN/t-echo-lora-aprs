/*
 * Host test of src/beacon.c: when the tracker sends a position report.
 *
 * Copyright (c) 2026 SP9TKN, MIT license (see COPYING).
 */

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "beacon.h"

static int fails, checks;
#define CHECK(cond, ...) do { checks++; if(!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while(0)

// a point `m` metres north of (lat, lon)
static float north(float lat, float m) { return lat + m / 111195.0f; }

static beacon_fix_t fix_at(float lat, float lon, float kmh, float heading)
{
	beacon_fix_t f = { lat, lon, kmh >= 0.0f, kmh >= 0.0f ? kmh / 3.6f : 0.0f, heading };
	return f;
}

static void test_config(void)
{
	beacon_config_t c, d;
	uint8_t b[BEACON_CONFIG_LEN];

	beacon_config_default(&c);
	CHECK(c.mode == BEACON_MODE_STANDARD && c.wx_interval_min == 5, "defaults: standard mode, weather every 5 min");
	beacon_config_encode(&c, b);
	CHECK(b[0] == 1 && b[1] == 0 && b[2] == 120 && b[3] == 0 && b[16] == 5 && b[17] == 0 && b[19] == 0, "encoding of the defaults");
	memset(&d, 0xAA, sizeof(d));
	{
		uint8_t b2[BEACON_CONFIG_LEN];
		bool ok = beacon_config_decode(&d, b, sizeof(b));
		beacon_config_encode(&d, b2);
		CHECK(ok && memcmp(b, b2, sizeof(b)) == 0 && d.slow_rate_s == 120 && d.turn_slope == 60, "round trip");
	}
	CHECK(beacon_config_decode(&d, b, BEACON_CONFIG_MIN_LEN), "17 bytes are enough");
	CHECK(!beacon_config_decode(&d, b, BEACON_CONFIG_MIN_LEN - 1), "16 bytes rejected");
	CHECK(!beacon_config_decode(&d, b, 0) && !beacon_config_decode(&d, NULL, 20), "empty rejected");

	struct { int off; uint8_t val; const char *what; } bad[] = {
		{ 0, 2, "version 2" }, { 1, 3, "mode 3" },
		{ 2, 29, "slow rate 29 s" }, { 5, 14, "fast rate 14 s" }, { 5, 121, "fast rate above slow rate" },
		{ 4, 0, "slow speed 0" }, { 7, 5, "fast speed = slow speed" }, { 7, 251, "fast speed 251 km/h" },
		{ 10, 14, "turn time 14 s" }, { 11, 4, "turn angle 4°" }, { 11, 121, "turn angle 121°" },
		{ 13, 241, "standing 241 min" }, { 14, 14, "fixed interval 14 s" }, { 16, 0, "weather 0 min" }, { 16, 61, "weather 61 min" },
	};
	for(size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
		uint8_t x[BEACON_CONFIG_LEN];
		memcpy(x, b, sizeof(x));
		x[bad[i].off] = bad[i].val;
		if(bad[i].off == 2 || bad[i].off == 5 || bad[i].off == 14) {
			x[bad[i].off + 1] = 0;
		}
		d = c;
		d.slow_rate_s = 999; // must stay unchanged
		CHECK(!beacon_config_decode(&d, x, sizeof(x)) && d.slow_rate_s == 999, "rejected: %s", bad[i].what);
	}
	{
		uint8_t x[BEACON_CONFIG_LEN];
		memcpy(x, b, sizeof(x));
		x[8] = 0x89; x[9] = 0x13; // 5001 m
		CHECK(!beacon_config_decode(&d, x, sizeof(x)), "rejected: min. distance 5001 m");
		x[8] = 0x88; // 5000 m
		CHECK(beacon_config_decode(&d, x, sizeof(x)) && d.min_dist_m == 5000, "min. distance 5000 m accepted");
		x[13] = 0;
		CHECK(beacon_config_decode(&d, x, sizeof(x)) && d.standing_min == 0, "no reports while standing (0) accepted");
	}
}

static void test_smart_interval(void)
{
	beacon_config_t c;
	beacon_config_default(&c); // 120 s at or below 5 km/h, 60 s at or above 40 km/h
	CHECK(beacon_smart_interval_s(&c, 0.0f) == 120, "standing: slow rate");
	CHECK(beacon_smart_interval_s(&c, 5.0f) == 120, "at the slow speed: slow rate");
	CHECK(beacon_smart_interval_s(&c, 40.0f) == 60, "at the fast speed: fast rate");
	CHECK(beacon_smart_interval_s(&c, 100.0f) == 60, "above the fast speed: fast rate");
	CHECK(beacon_smart_interval_s(&c, 30.0f) == 80, "30 km/h: 60 * 40 / 30 = 80 s");
	CHECK(beacon_smart_interval_s(&c, 10.0f) == 120, "10 km/h: 240 s capped to the slow rate");
}

static void test_standard(void)
{
	beacon_config_t c;
	beacon_state_t s;
	beacon_config_default(&c);
	memset(&s, 0, sizeof(s));
	const float lat = 50.0f, lon = 18.5f;

	beacon_fix_t f = fix_at(lat, lon, 0.0f, 90.0f);
	CHECK(beacon_position_due(&c, &s, &f, 1000) == BEACON_FIRST, "first fix sent at once");
	beacon_position_sent(&s, &f, 1000);
	CHECK(beacon_position_due(&c, &s, &f, 1000 + 1800000) == BEACON_NONE, "30 min exactly: not yet (original: more than 30 min)");
	CHECK(beacon_position_due(&c, &s, &f, 1000 + 1800001) == BEACON_TIME, "after 30 min");

	f = fix_at(lat, lon, 3.5f, 119.0f); // below 1 m/s: heading ignored
	CHECK(beacon_position_due(&c, &s, &f, 60000) == BEACON_NONE, "turn below 3.6 km/h ignored");
	f = fix_at(lat, lon, 4.0f, 119.0f);
	CHECK(beacon_position_due(&c, &s, &f, 60000) == BEACON_NONE, "29° turn: no");
	f = fix_at(lat, lon, 4.0f, 120.5f);
	CHECK(beacon_position_due(&c, &s, &f, 60000) == BEACON_TURN, "30° turn: yes");
	f = fix_at(lat, lon, 50.0f, 61.0f); // across 0°: 90 -> 61 = 29°
	CHECK(beacon_position_due(&c, &s, &f, 60000) == BEACON_NONE, "29° the other way: no");

	f = fix_at(north(lat, 1990.0f), lon, 50.0f, 90.0f);
	CHECK(beacon_position_due(&c, &s, &f, 60000) == BEACON_NONE, "1990 m: no");
	f = fix_at(north(lat, 2010.0f), lon, 50.0f, 90.0f);
	CHECK(beacon_position_due(&c, &s, &f, 60000) == BEACON_DISTANCE, "2 km: yes");

	beacon_position_sent(&s, &f, 60000);
	s.force = true;
	CHECK(beacon_position_due(&c, &s, &f, 61000) == BEACON_FIRST && (beacon_position_sent(&s, &f, 61000), !s.force), "forced report, then the force is cleared");

	beacon_fix_t nohd = fix_at(lat, lon, -1.0f, 0.0f); // no speed/heading: the last heading is kept
	beacon_position_sent(&s, &nohd, 62000);
	CHECK(s.last_heading == 90.0f, "a fix without heading keeps the last heading");
}

static void test_smart(void)
{
	beacon_config_t c;
	beacon_state_t s;
	beacon_config_default(&c);
	c.mode = BEACON_MODE_SMART; // 120 s / 5 km/h, 60 s / 40 km/h, 100 m, turn 12° + 60 / v after 15 s, standing 15 min
	memset(&s, 0, sizeof(s));
	const float lat = 50.0f, lon = 18.5f;

	beacon_fix_t f = fix_at(lat, lon, 0.0f, 0.0f);
	beacon_position_sent(&s, &f, 0);

	// standing still: only the standing report
	CHECK(beacon_position_due(&c, &s, &f, 600000) == BEACON_NONE, "standing, 10 min: nothing");
	CHECK(beacon_position_due(&c, &s, &f, 900000) == BEACON_STANDING, "standing, 15 min: still-here report");
	f = fix_at(north(lat, 60.0f), lon, 0.0f, 0.0f);
	CHECK(beacon_position_due(&c, &s, &f, 899000) == BEACON_NONE, "drift of 60 m (below 100 m) does not count as moving");
	c.standing_min = 0;
	CHECK(beacon_position_due(&c, &s, &f, 3600000) == BEACON_NONE, "standing reports off");
	c.standing_min = 15;

	// moving at 30 km/h: every 80 s if at least 100 m away
	f = fix_at(north(lat, 600.0f), lon, 30.0f, 0.0f);
	CHECK(beacon_position_due(&c, &s, &f, 79000) == BEACON_NONE, "30 km/h after 79 s: no");
	CHECK(beacon_position_due(&c, &s, &f, 80000) == BEACON_TIME, "30 km/h after 80 s: yes");
	// fast: 60 s
	f = fix_at(north(lat, 1500.0f), lon, 90.0f, 0.0f);
	CHECK(beacon_position_due(&c, &s, &f, 59000) == BEACON_NONE && beacon_position_due(&c, &s, &f, 60000) == BEACON_TIME, "90 km/h: every 60 s");

	// turns: threshold 12 + 60 / v
	beacon_position_sent(&s, &f, 100000);
	f = fix_at(north(lat, 1700.0f), lon, 60.0f, 12.5f); // 60 km/h: 13°
	CHECK(beacon_position_due(&c, &s, &f, 110000) == BEACON_NONE, "turn too soon (10 s < 15 s)");
	CHECK(beacon_position_due(&c, &s, &f, 115000) == BEACON_NONE, "12.5° at 60 km/h (threshold 13°): no");
	f.heading_deg = 13.5f;
	CHECK(beacon_position_due(&c, &s, &f, 115000) == BEACON_TURN, "13.5° at 60 km/h: turn report");
	f = fix_at(north(lat, 1700.0f), lon, 6.0f, 21.0f); // 6 km/h: threshold 22°
	CHECK(beacon_position_due(&c, &s, &f, 115000) == BEACON_NONE, "21° at 6 km/h (threshold 22°): no");
	f.heading_deg = 23.0f;
	CHECK(beacon_position_due(&c, &s, &f, 115000) == BEACON_TURN, "23° at 6 km/h: turn report");
	f = fix_at(north(lat, 1550.0f), lon, 60.0f, 90.0f); // only 50 m away
	CHECK(beacon_position_due(&c, &s, &f, 115000) == BEACON_NONE, "turn within 100 m of the last report: no");
	f = fix_at(north(lat, 1700.0f), lon, 1.5f, 180.0f); // below 2 km/h
	CHECK(beacon_position_due(&c, &s, &f, 115000) == BEACON_NONE, "heading noise below 2 km/h: no turn report");
}

static void test_fixed(void)
{
	beacon_config_t c;
	beacon_state_t s;
	beacon_config_default(&c);
	c.mode = BEACON_MODE_FIXED;
	c.fixed_interval_s = 120;
	memset(&s, 0, sizeof(s));
	beacon_fix_t f = fix_at(50.0f, 18.5f, 0.0f, 0.0f);
	CHECK(beacon_position_due(&c, &s, &f, 5000) == BEACON_FIRST, "fixed: first fix");
	beacon_position_sent(&s, &f, 5000);
	CHECK(beacon_position_due(&c, &s, &f, 124999) == BEACON_NONE, "fixed: 119.999 s");
	CHECK(beacon_position_due(&c, &s, &f, 125000) == BEACON_FIXED, "fixed: 120 s, also standing still");
	f = fix_at(north(50.0f, 5000.0f), 18.5f, 100.0f, 270.0f);
	CHECK(beacon_position_due(&c, &s, &f, 60000) == BEACON_NONE, "fixed: no turn or distance reports");
	c.wx_interval_min = 10;
	CHECK(beacon_wx_interval_ms(&c) == 600000, "weather every 10 min");
}

static void test_presets(void)
{
	CHECK(beacon_preset_for_symbol('/', '[') == BEACON_PRESET_WALK, "person on foot: walking");
	CHECK(beacon_preset_for_symbol('/', 'b') == BEACON_PRESET_BIKE, "bicycle: bicycle");
	const char car[] = "<>jvkuU";
	for(const char *c = car; *c; c++) {
		CHECK(beacon_preset_for_symbol('/', *c) == BEACON_PRESET_CAR, "/%c: car", *c);
	}
	CHECK(beacon_preset_for_symbol('/', '_') == BEACON_PRESET_NONE && beacon_preset_for_symbol('\\', 'b') == BEACON_PRESET_NONE
			&& beacon_preset_for_symbol('/', '-') == BEACON_PRESET_NONE, "other symbols: no preset");

	beacon_config_t c, d;
	uint8_t b[BEACON_CONFIG_LEN];
	beacon_config_default(&c);
	c.mode = BEACON_MODE_FIXED; c.standing_min = 7; c.fixed_interval_s = 99; c.wx_interval_min = 9;
	beacon_apply_preset(&c, BEACON_PRESET_CAR);
	CHECK(c.slow_speed_kmh == 10 && c.fast_speed_kmh == 70 && c.turn_min_deg == 10 && c.turn_slope == 80 && c.min_dist_m == 100
			&& c.mode == BEACON_MODE_FIXED && c.standing_min == 7 && c.fixed_interval_s == 99 && c.wx_interval_min == 9,
			"car preset: smart values set, mode and other intervals kept");
	beacon_apply_preset(&c, BEACON_PRESET_WALK);
	CHECK(c.slow_speed_kmh == 3 && c.fast_speed_kmh == 15 && c.min_dist_m == 50 && c.turn_time_s == 20, "walking preset");
	for(int p = BEACON_PRESET_WALK; p <= BEACON_PRESET_CAR; p++) {
		beacon_apply_preset(&c, (beacon_preset_t)p);
		beacon_config_encode(&c, b);
		CHECK(beacon_config_decode(&d, b, sizeof(b)), "preset %d passes the firmware limits", p);
	}
	d = c;
	beacon_apply_preset(&c, BEACON_PRESET_NONE);
	CHECK(memcmp(&c, &d, sizeof(c)) == 0, "no preset: nothing changed");
}

int main(void)
{
	test_presets();
	test_config();
	test_smart_interval();
	test_standard();
	test_smart();
	test_fixed();
	printf("%s: %d checks, %d failed\n", fails ? "FAILED" : "OK", checks, fails);
	return fails ? 1 : 0;
}
