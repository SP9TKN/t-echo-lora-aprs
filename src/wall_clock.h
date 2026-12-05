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

#ifndef WALL_CLOCK_H
#define WALL_CLOCK_H

/**@file
 *
 * @brief Wall Clock subsystem.
 *
 * @details
 * This module tracks the wall clock time. The current time value can be set by
 * the user.
 *
 * Important: do not expect the time returned by this module to be monotonic.
 * It can jump at any time (whenever @ref wall_clock_set() is called)!
 *
 * Internally, this module uses the @ref time_base module to track time deltas
 * between function calls. It therefore can only be as precise in the long term
 * as the time_base reference if no external updates occur.
 */

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <time.h>

#include "nmea.h"

/**@brief Daylight saving time rules for the local time display. */
typedef enum
{
	WALL_CLOCK_DST_NONE = 0, /**< Fixed offset, no DST. */
	WALL_CLOCK_DST_EU   = 1, /**< +1 h from the last Sunday in March 01:00 UTC
	                              to the last Sunday in October 01:00 UTC. */

	WALL_CLOCK_DST_NUM_RULES
} wall_clock_dst_rule_t;

/** Allowed range of the standard time offset to UTC in minutes. */
#define WALL_CLOCK_TZ_OFFSET_MIN  (-720)
#define WALL_CLOCK_TZ_OFFSET_MAX  840

/** Length of the stored time zone setting (SETTINGS_ID_TIMEZONE):
 *  [0..1] int16 standard time offset to UTC in minutes (little endian)
 *  [2]    DST rule (wall_clock_dst_rule_t)
 *  [3]    reserved, 0
 */
#define WALL_CLOCK_TZ_SETTING_LEN 4

/**@brief Initialize the Time Base subsystem.
 */
void wall_clock_init(void);

/**@brief Returns the current UNIX time in seconds.
 * @details
 * UNIX time represents the seconds since 1970-01-01 00:00:00 UTC. If the clock
 * has never been set, time starts counting at 0.
 *
 * @returns   The UNIX time in seconds.
 */
uint64_t wall_clock_get_unix(void);

/**@brief Returns the current UTC.
 * @details
 * If the clock has never been set, it starts counting at 1970-01-01 00:00:00 UTC.
 *
 * @param[out] time   Pointer to the time structure to fill with the current time.
 */
void wall_clock_get_utc(struct tm *time);

bool wall_clock_is_valid(void);

/**@brief Set the current time from an NMEA datetime structure.
 * @details
 * The internal time will be set immediately and continue running from there.
 *
 * @param[in] datetime    Pointer to the datetime structure with the new time.
 */
void wall_clock_set_from_gnss(const nmea_datetime_t *datetime);

/**@brief Set the current time from a UNIX time (e.g. sent by the web configurator).
 * @details Ignored for times before 1980.
 */
void wall_clock_set_unix(uint64_t unix_time);

/**@brief Set the time zone used by @ref wall_clock_get_local().
 * @details
 * Only affects the displayed local time; all APRS timestamps stay in UTC.
 * Default after start: UTC.
 *
 * @param[in] offset_min  Standard time offset to UTC in minutes.
 * @param[in] dst_rule    One of @ref wall_clock_dst_rule_t.
 * @returns   false (old setting kept) if a value is out of range.
 */
bool wall_clock_set_timezone(int16_t offset_min, uint8_t dst_rule);

/**@brief Get the configured time zone. */
void wall_clock_get_timezone(int16_t *offset_min, uint8_t *dst_rule);

/**@brief Decode and apply a stored time zone setting (see WALL_CLOCK_TZ_SETTING_LEN).
 * @returns   false (old setting kept) if length or values are invalid.
 */
bool wall_clock_set_timezone_setting(const uint8_t *data, size_t len);

/**@brief Encode the time zone setting into WALL_CLOCK_TZ_SETTING_LEN bytes. */
void wall_clock_encode_timezone_setting(int16_t offset_min, uint8_t dst_rule, uint8_t *data);

/**@brief Check whether EU daylight saving time is in effect at the given UNIX time. */
bool wall_clock_eu_dst_active(uint64_t unix_time);

/**@brief Returns the current local time.
 *
 * @param[out] time        Local time.
 * @param[out] label       Zone label valid right now, e.g. "CEST" or "UTC+2" (may be NULL).
 * @param[in]  label_size  Size of the label buffer (at least 10 bytes recommended).
 */
void wall_clock_get_local(struct tm *time, char *label, size_t label_size);

/**@brief Convert a UNIX time to local time in the configured time zone (label may be NULL). */
void wall_clock_unix_to_local(uint64_t unix_time, struct tm *time, char *label, size_t label_size);

/**@brief Short name of a time zone setting for menus, e.g. "CET/CEST", "UTC+2". */
void wall_clock_format_timezone(int16_t offset_min, uint8_t dst_rule, char *buf, size_t buf_size);

#endif // WALL_CLOCK_H
