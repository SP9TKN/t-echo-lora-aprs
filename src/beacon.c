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
 */

#include <string.h>

#include "utils.h"
#include "beacon.h"

// rules of the original firmware (standard mode)
#define STD_HEADING_MIN_SPEED_MPS   1.0f      // ignore heading changes below this speed
#define STD_HEADING_DELTA_DEG      30.0f      // report when the heading changed this much
#define STD_MAX_INTERVAL_MS     1800000u      // report at least this often
#define STD_MAX_DISTANCE_M       2000.0f      // report after this distance

// SmartBeaconing: no turn reports below this speed (the GNSS heading is noise there)
#define SMART_TURN_MIN_SPEED_KMH    2.0f


static uint16_t get_u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static void put_u16(uint8_t *p, uint16_t v) { p[0] = v & 0xFF; p[1] = v >> 8; }


void beacon_config_default(beacon_config_t *cfg)
{
	cfg->mode             = BEACON_MODE_STANDARD;
	cfg->slow_rate_s      = 120;
	cfg->slow_speed_kmh   = 5;
	cfg->fast_rate_s      = 60;
	cfg->fast_speed_kmh   = 40;
	cfg->min_dist_m       = 100;
	cfg->turn_time_s      = 15;
	cfg->turn_min_deg     = 12;
	cfg->turn_slope       = 60;
	cfg->standing_min     = 15;
	cfg->fixed_interval_s = 300;
	cfg->wx_interval_min  = 5;
}


bool beacon_config_decode(beacon_config_t *cfg, const uint8_t *data, size_t len)
{
	if(!data || len < BEACON_CONFIG_MIN_LEN || len > BEACON_CONFIG_LEN || data[0] != BEACON_CONFIG_VERSION) {
		return false;
	}

	beacon_config_t c;
	c.mode             = data[1];
	c.slow_rate_s      = get_u16(data + 2);
	c.slow_speed_kmh   = data[4];
	c.fast_rate_s      = get_u16(data + 5);
	c.fast_speed_kmh   = data[7];
	c.min_dist_m       = get_u16(data + 8);
	c.turn_time_s      = data[10];
	c.turn_min_deg     = data[11];
	c.turn_slope       = data[12];
	c.standing_min     = data[13];
	c.fixed_interval_s = get_u16(data + 14);
	c.wx_interval_min  = data[16];

	if(c.mode > BEACON_MODE_FIXED
			|| c.slow_rate_s < 30 || c.slow_rate_s > 3600
			|| c.fast_rate_s < 15 || c.fast_rate_s > c.slow_rate_s
			|| c.slow_speed_kmh < 1 || c.fast_speed_kmh <= c.slow_speed_kmh || c.fast_speed_kmh > 250
			|| c.min_dist_m > 5000
			|| c.turn_time_s < 15
			|| c.turn_min_deg < 5 || c.turn_min_deg > 120
			|| c.standing_min > 240
			|| c.fixed_interval_s < 15 || c.fixed_interval_s > 3600
			|| c.wx_interval_min < 1 || c.wx_interval_min > 60) {
		return false;
	}

	*cfg = c;
	return true;
}


void beacon_config_encode(const beacon_config_t *cfg, uint8_t *data)
{
	memset(data, 0, BEACON_CONFIG_LEN);
	data[0] = BEACON_CONFIG_VERSION;
	data[1] = cfg->mode;
	put_u16(data + 2, cfg->slow_rate_s);
	data[4] = cfg->slow_speed_kmh;
	put_u16(data + 5, cfg->fast_rate_s);
	data[7] = cfg->fast_speed_kmh;
	put_u16(data + 8, cfg->min_dist_m);
	data[10] = cfg->turn_time_s;
	data[11] = cfg->turn_min_deg;
	data[12] = cfg->turn_slope;
	data[13] = cfg->standing_min;
	put_u16(data + 14, cfg->fixed_interval_s);
	data[16] = cfg->wx_interval_min;
}


beacon_preset_t beacon_preset_for_symbol(char table, char symbol)
{
	if(table != '/') {
		return BEACON_PRESET_NONE;
	}

	switch(symbol) {
		case '[': return BEACON_PRESET_WALK;              // person on foot
		case 'b': return BEACON_PRESET_BIKE;              // bicycle
		case '<': case '>': case 'j': case 'v':           // motorcycle, car, jeep, van,
		case 'k': case 'u': case 'U':                     // pickup truck, semi truck, bus
			return BEACON_PRESET_CAR;
		default:
			return BEACON_PRESET_NONE;
	}
}


void beacon_apply_preset(beacon_config_t *cfg, beacon_preset_t preset)
{
	//                                  slow rate, speed, fast rate, speed, min. dist., turn time, angle, slope
	static const uint16_t P[3][8] = {
		{120,  3, 60, 15,  50, 20, 12, 60}, // walking
		{120,  5, 60, 40, 100, 15, 12, 60}, // bicycle
		{120, 10, 60, 70, 100, 15, 10, 80}, // car
	};

	if(preset < BEACON_PRESET_WALK || preset > BEACON_PRESET_CAR) {
		return;
	}

	const uint16_t *p = P[preset];
	cfg->slow_rate_s    = p[0];
	cfg->slow_speed_kmh = (uint8_t)p[1];
	cfg->fast_rate_s    = p[2];
	cfg->fast_speed_kmh = (uint8_t)p[3];
	cfg->min_dist_m     = p[4];
	cfg->turn_time_s    = (uint8_t)p[5];
	cfg->turn_min_deg   = (uint8_t)p[6];
	cfg->turn_slope     = (uint8_t)p[7];
}


uint32_t beacon_smart_interval_s(const beacon_config_t *cfg, float speed_kmh)
{
	if(speed_kmh <= cfg->slow_speed_kmh) {
		return cfg->slow_rate_s;
	}
	if(speed_kmh >= cfg->fast_speed_kmh) {
		return cfg->fast_rate_s;
	}

	// in between, the interval is inversely proportional to the speed
	float rate = (float)cfg->fast_rate_s * (float)cfg->fast_speed_kmh / speed_kmh;
	if(rate > cfg->slow_rate_s) {
		rate = cfg->slow_rate_s;
	}
	return (uint32_t)(rate + 0.5f);
}


static float heading_delta(float a, float b)
{
	float d = a - b;
	while(d < -180.0f) d += 360.0f;
	while(d > 180.0f)  d -= 360.0f;
	return (d < 0.0f) ? -d : d;
}


beacon_reason_t beacon_position_due(const beacon_config_t *cfg, const beacon_state_t *st,
		const beacon_fix_t *fix, uint64_t now_ms)
{
	if(!st->sent || st->force) {
		return BEACON_FIRST;
	}

	uint64_t since_ms = (now_ms > st->last_pos_ms) ? (now_ms - st->last_pos_ms) : 0;
	float distance = great_circle_distance_m(fix->lat, fix->lon, st->last_lat, st->last_lon);

	switch(cfg->mode) {
		case BEACON_MODE_FIXED:
			return (since_ms >= (uint64_t)cfg->fixed_interval_s * 1000u) ? BEACON_FIXED : BEACON_NONE;

		case BEACON_MODE_SMART:
			{
				float speed_kmh = fix->speed_heading_valid ? fix->speed_mps * 3.6f : 0.0f;
				bool moved = distance >= (float)cfg->min_dist_m;

				if(moved && since_ms >= (uint64_t)beacon_smart_interval_s(cfg, speed_kmh) * 1000u) {
					return BEACON_TIME;
				}

				if(moved && fix->speed_heading_valid && speed_kmh >= SMART_TURN_MIN_SPEED_KMH
						&& since_ms >= (uint64_t)cfg->turn_time_s * 1000u) {
					float threshold = (float)cfg->turn_min_deg + (float)cfg->turn_slope / speed_kmh;
					if(heading_delta(fix->heading_deg, st->last_heading) > threshold) {
						return BEACON_TURN;
					}
				}

				if(!moved && cfg->standing_min != 0 && since_ms >= (uint64_t)cfg->standing_min * 60000u) {
					return BEACON_STANDING;
				}
				return BEACON_NONE;
			}

		case BEACON_MODE_STANDARD:
		default:
			if(since_ms > STD_MAX_INTERVAL_MS) {
				return BEACON_TIME;
			}
			if(fix->speed_heading_valid && fix->speed_mps >= STD_HEADING_MIN_SPEED_MPS
					&& heading_delta(fix->heading_deg, st->last_heading) >= STD_HEADING_DELTA_DEG) {
				return BEACON_TURN;
			}
			if(distance >= STD_MAX_DISTANCE_M) {
				return BEACON_DISTANCE;
			}
			return BEACON_NONE;
	}
}


void beacon_position_sent(beacon_state_t *st, const beacon_fix_t *fix, uint64_t now_ms)
{
	if(fix->speed_heading_valid) {
		st->last_heading = fix->heading_deg;
	}
	st->last_lat = fix->lat;
	st->last_lon = fix->lon;
	st->last_pos_ms = now_ms;
	st->sent = true;
	st->force = false;
}


uint32_t beacon_wx_interval_ms(const beacon_config_t *cfg)
{
	return (uint32_t)cfg->wx_interval_min * 60000u;
}


const char *beacon_reason_name(beacon_reason_t reason)
{
	switch(reason) {
		case BEACON_FIRST:    return "first fix";
		case BEACON_TIME:     return "interval";
		case BEACON_TURN:     return "turn";
		case BEACON_DISTANCE: return "distance";
		case BEACON_STANDING: return "standing";
		case BEACON_FIXED:    return "fixed interval";
		default:              return "none";
	}
}
