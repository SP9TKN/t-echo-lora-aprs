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
 * Temperature-dependent correction of the BME280 readings. See wx_calib.h.
 */

#include <stdint.h>
#include <string.h>
#include <math.h>

#include <nrf_error.h>

#ifndef WX_CALIB_HOST_TEST
#include "bme280.h"
#include "time_base.h"
#define NOW_MS() time_base_get()
#else
extern uint64_t wx_calib_test_now_ms;
#define NOW_MS() wx_calib_test_now_ms
#endif

#include "wx_calib.h"

// sanity limits for a single point
#define LIMIT_T_MIN_CENTI   (-6000)   // -60 degC
#define LIMIT_T_MAX_CENTI   ( 9000)   // +90 degC
#define LIMIT_DT_CENTI      ( 5000)   // +-50 degC
#define LIMIT_DRH_CENTI     ( 5000)   // +-50 %rH
#define LIMIT_DP_PA         (10000)   // +-100 hPa

static uint8_t m_flags = 0;
static uint8_t m_npoints = 0;
static uint8_t m_tau_min = 0;   // warm-up time constant, 0 = default

// heating model state: level m_level0 at time m_level_time, then exponential
// approach to 1 (GNSS powered) or 0 (GNSS off)
static bool     m_heating = false;
static float    m_level0 = 0.0f;
static uint64_t m_level_time = 0;
static float   m_t[WX_CALIB_MAX_POINTS];     // raw temperature [degC]
static float   m_dt[WX_CALIB_MAX_POINTS];    // [degC]
static float   m_drh[WX_CALIB_MAX_POINTS];   // [%rH]
static float   m_dp[WX_CALIB_MAX_POINTS];    // [hPa]


static int16_t get_i16(const uint8_t *p)
{
	return (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}


ret_code_t wx_calib_check(const uint8_t *data, size_t len)
{
	if(len < WX_CALIB_HEADER_LEN) {
		return NRF_ERROR_INVALID_LENGTH;
	}

	if(data[0] != WX_CALIB_VERSION) {
		return NRF_ERROR_NOT_SUPPORTED;
	}

	uint8_t n = data[2];
	if(n > WX_CALIB_MAX_POINTS) {
		return NRF_ERROR_INVALID_DATA;
	}

	// settings records are padded to multiples of 4 bytes, the serialized
	// size is always a multiple of 4, so the length must match exactly
	size_t needed = WX_CALIB_HEADER_LEN + (size_t)n * WX_CALIB_POINT_LEN;
	if(len < needed || len > needed + 3) {
		return NRF_ERROR_INVALID_LENGTH;
	}

	int32_t t_prev = INT32_MIN;
	for(uint8_t i = 0; i < n; i++) {
		const uint8_t *p = data + WX_CALIB_HEADER_LEN + i * WX_CALIB_POINT_LEN;
		int32_t t   = get_i16(p + 0);
		int32_t dt  = get_i16(p + 2);
		int32_t drh = get_i16(p + 4);
		int32_t dp  = get_i16(p + 6);

		if(t < LIMIT_T_MIN_CENTI || t > LIMIT_T_MAX_CENTI || t <= t_prev) {
			return NRF_ERROR_INVALID_DATA;
		}

		if(dt < -LIMIT_DT_CENTI || dt > LIMIT_DT_CENTI
				|| drh < -LIMIT_DRH_CENTI || drh > LIMIT_DRH_CENTI
				|| dp < -LIMIT_DP_PA || dp > LIMIT_DP_PA) {
			return NRF_ERROR_INVALID_DATA;
		}

		t_prev = t;
	}

	return NRF_SUCCESS;
}


ret_code_t wx_calib_set(const uint8_t *data, size_t len)
{
	ret_code_t err_code = wx_calib_check(data, len);
	if(err_code != NRF_SUCCESS) {
		return err_code;
	}

	uint8_t n = data[2];

	for(uint8_t i = 0; i < n; i++) {
		const uint8_t *p = data + WX_CALIB_HEADER_LEN + i * WX_CALIB_POINT_LEN;
		m_t[i]   = get_i16(p + 0) * 0.01f;
		m_dt[i]  = get_i16(p + 2) * 0.01f;
		m_drh[i] = get_i16(p + 4) * 0.01f;
		m_dp[i]  = get_i16(p + 6) * 0.01f;
	}

	m_npoints = n;
	m_flags = data[1];

	// keep the warm-up level continuous when the time constant changes
	// (not needed while cold, e.g. when the table is loaded at startup)
	if(m_heating || m_level0 != 0.0f) {
		uint64_t now = NOW_MS();
		m_level0 = wx_calib_heat_level(now);
		m_level_time = now;
	}
	m_tau_min = data[3];

	return NRF_SUCCESS;
}


static float tau_ms(void)
{
	return (float)(m_tau_min ? m_tau_min : WX_CALIB_DEFAULT_TAU_MIN) * 60000.0f;
}


float wx_calib_heat_level(uint64_t now_ms)
{
	float target = m_heating ? 1.0f : 0.0f;
	float elapsed = (now_ms > m_level_time) ? (float)(now_ms - m_level_time) : 0.0f;

	return target + (m_level0 - target) * expf(-elapsed / tau_ms());
}


void wx_calib_set_heating(bool heating, uint64_t now_ms)
{
	if(heating == m_heating) {
		return;
	}

	m_level0 = wx_calib_heat_level(now_ms);
	m_level_time = now_ms;
	m_heating = heating;
}


bool wx_calib_is_heating(void)
{
	return m_heating;
}


bool wx_calib_is_active(void)
{
	return (m_flags & WX_CALIB_FLAG_ENABLED) && (m_npoints > 0);
}


static float interpolate(const float *values, float t)
{
	if(t <= m_t[0]) {
		return values[0];
	}

	for(uint8_t i = 1; i < m_npoints; i++) {
		if(t <= m_t[i]) {
			float f = (t - m_t[i-1]) / (m_t[i] - m_t[i-1]);
			return values[i-1] + f * (values[i] - values[i-1]);
		}
	}

	return values[m_npoints - 1];
}


// exponent of the Magnus formula for the saturation vapour pressure over water
static float magnus_exponent(float t)
{
	return 17.62f * t / (243.12f + t);
}


void wx_calib_apply_level(float level, float t_raw, float rh_raw, float p_raw, float *p_t, float *p_rh, float *p_p)
{
	if(!wx_calib_is_active()) {
		*p_t  = t_raw;
		*p_rh = rh_raw;
		*p_p  = p_raw;
		return;
	}

	// share of the self-heating offsets to apply
	float k = 1.0f;
	if(m_flags & WX_CALIB_FLAG_HEATING) {
		k = (level < 0.0f) ? 0.0f : ((level > 1.0f) ? 1.0f : level);
	}

	float t = t_raw + k * interpolate(m_dt, t_raw);

	float rh = rh_raw;
	if(m_flags & WX_CALIB_FLAG_DEWPOINT) {
		// same vapour pressure, different saturation pressure
		rh *= expf(magnus_exponent(t_raw) - magnus_exponent(t));
	}
	rh += k * interpolate(m_drh, t_raw);

	if(rh < 0.0f) {
		rh = 0.0f;
	} else if(rh > 100.0f) {
		rh = 100.0f;
	}

	*p_t  = t;
	*p_rh = rh;
	*p_p  = p_raw + interpolate(m_dp, t_raw); // sensor offset, not caused by heating
}


void wx_calib_apply(float t_raw, float rh_raw, float p_raw, float *p_t, float *p_rh, float *p_p)
{
	wx_calib_apply_level(wx_calib_heat_level(NOW_MS()), t_raw, rh_raw, p_raw, p_t, p_rh, p_p);
}


#ifndef WX_CALIB_HOST_TEST
static void apply_current(float *p_t, float *p_rh, float *p_p)
{
	wx_calib_apply(bme280_get_temperature(), bme280_get_humidity(), bme280_get_pressure(),
			p_t, p_rh, p_p);
}


float wx_calib_temperature(void)
{
	float t, rh, p;
	apply_current(&t, &rh, &p);
	return t;
}


float wx_calib_humidity(void)
{
	float t, rh, p;
	apply_current(&t, &rh, &p);
	return rh;
}


float wx_calib_pressure(void)
{
	float t, rh, p;
	apply_current(&t, &rh, &p);
	return p;
}
#endif
