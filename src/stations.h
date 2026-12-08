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
 * Heard stations with their last position (for the "Circles" screen) and the
 * configuration of the distance rings on that screen.
 */

#ifndef STATIONS_H
#define STATIONS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define STATIONS_MAX          24
#define STATIONS_CALL_LEN     16

#define CIRCLES_MAX_RINGS     4
#define CIRCLES_SETTING_LEN   12
#define CIRCLES_RADIUS_MIN    1      // 0.1 km
#define CIRCLES_RADIUS_MAX    10000  // 1000 km

#define STATIONS_VIA_LEN      12
#define STATIONS_COMMENT_LEN  28

typedef struct {
	char     call[STATIONS_CALL_LEN];
	bool     has_pos;    /**< lat/lon/alt are known (from a position report) */
	float    lat;
	float    lon;
	float    alt;        /**< meters */
	uint64_t heard_ms;   /**< time_base time of the last frame */
	uint32_t heard_unix; /**< UNIX time of the last frame (0: the clock was not set) */
	uint16_t frames;     /**< frames heard from this station */
	float    rssi;       /**< of the last frame [dBm] */
	float    snr;        /**< of the last frame [dB] */
	char     table;      /**< symbol of the last position report */
	char     symbol;
	char     via[STATIONS_VIA_LEN];         /**< path of the last frame (digipeaters) */
	char     comment[STATIONS_COMMENT_LEN]; /**< comment of the last frame */
} station_t;

/** One received frame for stations_heard(). */
typedef struct {
	const char *call;
	bool        has_pos;
	float       lat, lon, alt;
	uint32_t    unix_time;  /**< 0: the clock is not set */
	float       rssi, snr;
	char        table, symbol;
	const char *via;
	const char *comment;
} stations_rx_t;

/**@brief A frame was heard: the entry of its station is updated (frames, signal, path,
 * comment; position only from position reports) and moved to the top. A new station
 * replaces the one heard longest ago if the list is full. */
void stations_heard(const stations_rx_t *rx, uint64_t now_ms);

/** Ring configuration (SETTINGS_ID_CIRCLES, little endian):
 *  [0]      number of rings (1..CIRCLES_MAX_RINGS)
 *  [1]      reserved (0)
 *  [2..3]   show stations heard within this many minutes (0 = all)
 *  [4..11]  ring radii in units of 0.1 km, strictly increasing, unused = 0
 */
typedef struct {
	uint8_t  n_rings;
	uint16_t max_age_min;
	uint16_t radius_100m[CIRCLES_MAX_RINGS];
} circles_config_t;

/**@brief Store the position of a heard station. An older entry of the same
 * call is replaced; if the list is full, the station heard longest ago is dropped. */
void stations_update(const char *call, float lat, float lon, uint64_t now_ms);

/**@brief Number of stored stations. */
uint8_t stations_count(void);

/**@brief Station by index, 0 = heard most recently. */
const station_t *stations_get(uint8_t index);

/**@brief Remove all stations. */
void stations_clear(void);

/**@brief Validate and apply a stored ring configuration.
 * @returns false (old configuration kept) if the data is invalid. */
bool circles_set_setting(const uint8_t *data, size_t len);

/**@brief Current ring configuration (default: one ring at 25 km, stations of the last 60 minutes). */
const circles_config_t *circles_get(void);

#endif // STATIONS_H
