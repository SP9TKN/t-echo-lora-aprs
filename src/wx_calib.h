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
 * Temperature-dependent correction of the BME280 readings (temperature,
 * humidity, pressure).
 *
 * The sensor sits inside the case close to the LoRa module and is heated by
 * the electronics, so its error depends on the ambient temperature. The
 * correction is a table of up to WX_CALIB_MAX_POINTS points indexed by the
 * RAW sensor temperature. Between points the corrections are interpolated
 * linearly, outside the table the first/last point is used.
 *
 * Per point: raw temperature, temperature offset, humidity offset and
 * pressure offset. Optionally the relative humidity is first recomputed
 * physically for the corrected temperature (the absolute humidity is
 * preserved, Magnus formula over water); the humidity offset is applied
 * afterwards.
 *
 * Heating model (WX_CALIB_FLAG_HEATING): the temperature and humidity offsets
 * describe the self-heating with the GNSS powered (tracker or "Keep GNSS
 * powered"), measured in the steady state. They are scaled with a warm-up
 * level that follows a first-order thermal model: it rises towards 1 while
 * the GNSS is powered and falls towards 0 when it is off, with the time
 * constant from header byte 3. The pressure offset is always applied.
 *
 * Serialized format (little endian), stored as SETTINGS_ID_WX_CALIB:
 *
 *   [0]  version (WX_CALIB_VERSION)
 *   [1]  flags (WX_CALIB_FLAG_*)
 *   [2]  number of points n (0..WX_CALIB_MAX_POINTS)
 *   [3]  warm-up time constant [minutes], 0 = WX_CALIB_DEFAULT_TAU_MIN
 *   then n times 8 bytes, sorted by strictly increasing raw temperature:
 *   int16 raw temperature [0.01 degC]
 *   int16 temperature offset [0.01 degC]
 *   int16 relative humidity offset [0.01 %rH]
 *   int16 pressure offset [Pa = 0.01 hPa]
 */

#ifndef WX_CALIB_H
#define WX_CALIB_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <sdk_errors.h>

#define WX_CALIB_VERSION         1
#define WX_CALIB_MAX_POINTS      16
#define WX_CALIB_HEADER_LEN      4
#define WX_CALIB_POINT_LEN       8
#define WX_CALIB_MAX_LEN         (WX_CALIB_HEADER_LEN + WX_CALIB_MAX_POINTS * WX_CALIB_POINT_LEN)

#define WX_CALIB_FLAG_ENABLED    (1 << 0) // apply the correction table
#define WX_CALIB_FLAG_DEWPOINT   (1 << 1) // recompute rH for the corrected temperature before the offset
#define WX_CALIB_FLAG_HEATING    (1 << 2) // temperature/rH offsets only with GNSS powered, scaled by the warm-up level

#define WX_CALIB_DEFAULT_TAU_MIN 20

/**@brief Validate serialized calibration data without applying it. */
ret_code_t wx_calib_check(const uint8_t *data, size_t len);

/**@brief Validate and apply serialized calibration data.
 * @details The active table is only replaced if the data is valid.
 */
ret_code_t wx_calib_set(const uint8_t *data, size_t len);

/**@brief True if a table with at least one point is loaded and enabled. */
bool wx_calib_is_active(void);

/**@brief Tell the heating model whether the GNSS is powered right now.
 * @details Call on every change. The warm-up level between two calls is
 * calculated exactly, so no periodic update is needed.
 */
void wx_calib_set_heating(bool heating, uint64_t now_ms);

/**@brief True while the GNSS is powered (as last reported). */
bool wx_calib_is_heating(void);

/**@brief Warm-up level 0..1 at the given time (1 = steady state with GNSS powered). */
float wx_calib_heat_level(uint64_t now_ms);

/**@brief Apply the active correction with an explicit warm-up level.
 * @details The level is only used if WX_CALIB_FLAG_HEATING is set.
 */
void wx_calib_apply_level(float level, float t_raw, float rh_raw, float p_raw, float *p_t, float *p_rh, float *p_p);

/**@brief Apply the active correction to raw values (current warm-up level). */
void wx_calib_apply(float t_raw, float rh_raw, float p_raw, float *p_t, float *p_rh, float *p_p);

/**@brief Corrected values of the latest BME280 readout. */
float wx_calib_temperature(void);
float wx_calib_humidity(void);
float wx_calib_pressure(void);

#endif // WX_CALIB_H
