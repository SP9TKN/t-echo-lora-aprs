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

#ifndef BEACON_H
#define BEACON_H

/**@file
 * @brief When the tracker transmits a position report (pure logic, no hardware).
 *
 * Three modes, stored as SETTINGS_ID_BEACONING:
 *  - standard: the rules of the original firmware: a heading change of 30° or
 *    more above 1 m/s, 2 km from the last report, at least every 30 minutes;
 *  - SmartBeaconing: the interval follows the speed (slow rate at or below the
 *    slow speed, fast rate at or above the fast speed, in between
 *    fast rate * fast speed / speed); a turn sends a report when the heading
 *    changed by more than turn_min_deg + turn_slope / speed (km/h); time and
 *    turn reports need a distance of min_dist_m from the last report; while
 *    standing still, a report every standing_min minutes;
 *  - fixed interval: a report every fixed_interval_s seconds.
 *
 * In every mode: the first fix after switching the tracker on is sent at once,
 * two transmissions are at least 15 s apart (tracker.c) and the weather report
 * goes out every wx_interval_min minutes.
 *
 * Stored format (little endian, BEACON_CONFIG_LEN bytes):
 *   [0] version (1)          [1] mode (beacon_mode_t)
 *   [2..3] slow rate [s]     [4] slow speed [km/h]
 *   [5..6] fast rate [s]     [7] fast speed [km/h]
 *   [8..9] min. distance [m] [10] min. time between turn reports [s]
 *   [11] min. turn angle [°] [12] turn slope [° * km/h]
 *   [13] standing interval [min], 0 = no reports while standing still
 *   [14..15] fixed interval [s]
 *   [16] weather report interval [min]
 *   [17..19] reserved (0)
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BEACON_CONFIG_VERSION     1
#define BEACON_CONFIG_LEN         20
#define BEACON_CONFIG_MIN_LEN     17

typedef enum {
	BEACON_MODE_STANDARD = 0,
	BEACON_MODE_SMART    = 1,
	BEACON_MODE_FIXED    = 2,
} beacon_mode_t;

typedef struct {
	uint8_t  mode;
	uint16_t slow_rate_s;
	uint8_t  slow_speed_kmh;
	uint16_t fast_rate_s;
	uint8_t  fast_speed_kmh;
	uint16_t min_dist_m;
	uint8_t  turn_time_s;
	uint8_t  turn_min_deg;
	uint8_t  turn_slope;
	uint8_t  standing_min;
	uint16_t fixed_interval_s;
	uint8_t  wx_interval_min;
} beacon_config_t;

/** The current GNSS fix as the tracker sees it. */
typedef struct {
	float lat, lon;
	bool  speed_heading_valid;
	float speed_mps;
	float heading_deg;
} beacon_fix_t;

/** What the tracker remembers about its last position report. */
typedef struct {
	bool     sent;          // a position was reported since the tracker started
	bool     force;         // report the next fix at once
	uint64_t last_pos_ms;
	float    last_lat, last_lon;
	float    last_heading;
} beacon_state_t;

typedef enum {
	BEACON_NONE = 0,
	BEACON_FIRST,       // first fix after switching the tracker on
	BEACON_TIME,        // interval elapsed (standard: 30 min, smart: speed dependent)
	BEACON_TURN,        // heading changed
	BEACON_DISTANCE,    // standard: 2 km from the last report
	BEACON_STANDING,    // smart: still here
	BEACON_FIXED,       // fixed interval
} beacon_reason_t;

/** SmartBeaconing presets (after the CA2RXU LoRa APRS tracker; turn reports at least 15 s apart). */
typedef enum {
	BEACON_PRESET_NONE = -1,
	BEACON_PRESET_WALK = 0,
	BEACON_PRESET_BIKE = 1,
	BEACON_PRESET_CAR  = 2,
} beacon_preset_t;

/** The preset that belongs to an APRS symbol: person on foot = walking, bicycle = bicycle,
 * motorcycle, car, jeep, van, trucks and bus = car; any other symbol: none. */
beacon_preset_t beacon_preset_for_symbol(char table, char symbol);

/** Set the SmartBeaconing values of a preset (mode, standing, fixed and weather intervals stay). */
void beacon_apply_preset(beacon_config_t *cfg, beacon_preset_t preset);

/** Defaults: standard mode; the SmartBeaconing values of a bicycle. */
void beacon_config_default(beacon_config_t *cfg);

/** Validate and decode a stored setting. @returns false (cfg unchanged) if invalid. */
bool beacon_config_decode(beacon_config_t *cfg, const uint8_t *data, size_t len);

/** Encode into BEACON_CONFIG_LEN bytes. */
void beacon_config_encode(const beacon_config_t *cfg, uint8_t *data);

/** SmartBeaconing interval at the given speed [s]. */
uint32_t beacon_smart_interval_s(const beacon_config_t *cfg, float speed_kmh);

/** Is a position report due for this fix? */
beacon_reason_t beacon_position_due(const beacon_config_t *cfg, const beacon_state_t *st,
		const beacon_fix_t *fix, uint64_t now_ms);

/** Remember a position report that was just sent. */
void beacon_position_sent(beacon_state_t *st, const beacon_fix_t *fix, uint64_t now_ms);

/** Interval between two weather reports [ms]. */
uint32_t beacon_wx_interval_ms(const beacon_config_t *cfg);

/** Short name of a reason, for the log. */
const char *beacon_reason_name(beacon_reason_t reason);

#endif // BEACON_H
