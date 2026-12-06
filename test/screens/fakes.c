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
 * Hardware fakes for the screen renderer (test/screens).
 */

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "lora.h"
#include "bme280.h"
#include "settings.h"

/* time base: set by the renderer */
uint64_t g_time_ms = 0;

uint64_t time_base_get(void)
{
	return g_time_ms;
}

/* BME280: raw readout of a T-Echo warmed up by the GNSS */
bool  bme280_is_present(void)       { return true; }
float bme280_get_temperature(void)  { return 26.85f; }
float bme280_get_humidity(void)     { return 45.20f; }
float bme280_get_pressure(void)     { return 990.62f; }

/* LoRa: Polish LoRa-APRS parameters */
const char *LORA_PWR_STRINGS[LORA_PWR_NUM_ENTRIES] = {
	"+22 dBm", "+20 dBm", "+17 dBm", "+14 dBm", "+10 dBm", "0 dBm", "-9 dBm"
};

lora_pwr_t lora_get_power(void)                     { return LORA_PWR_PLUS_20_DBM; }
ret_code_t lora_set_power(lora_pwr_t power)         { (void)power; return NRF_SUCCESS; }
uint32_t   lora_get_rf_freq(void)                   { return 434855000; }
uint8_t    lora_get_spreading_factor(void)          { return 9; }
uint8_t    lora_get_bandwidth(void)                 { return 0x04; }
uint8_t    lora_get_coding_rate(void)               { return 3; }
uint8_t    lora_get_ldro(void)                      { return 0; }

const char* lora_power_to_str(lora_pwr_t power)
{
	return (power < LORA_PWR_NUM_ENTRIES) ? LORA_PWR_STRINGS[power] : NULL;
}

/* settings: only what the menu asks for */
ret_code_t settings_query(settings_id_t id, uint8_t *data, size_t *data_len)
{
	if(id == SETTINGS_ID_LAST_BLE_SYMBOL && *data_len >= 2) {
		data[0] = '/';
		data[1] = 'b';
		*data_len = 2;
		return NRF_SUCCESS;
	}

	return NRF_ERROR_NOT_FOUND;
}

/* track log: what the menu shows (3 tracks, the newest one recording now, 8 % of the memory used) */
#include "tracklog.h"
bool    fake_track_recording = true;
bool    tracklog_is_recording(void)  { return fake_track_recording; }
bool    tracklog_is_full(void)       { return false; }
uint8_t tracklog_used_percent(void)  { return 8; }

static const tracklog_track_t fake_tracks[] = {
	{1, 1796544180u, 1796547060u, 1312, 17450, 6, false}, // 4 Dec 2026, morning
	{2, 1796569920u, 1796571300u,  420,  4180, 2, false}, // 4 Dec 2026, afternoon
	{3, 1796630400u, 1796631000u,  180,  1260, 1, true},  // 5 Dec 2026, recording
};
uint8_t tracklog_track_count(void) { return (uint8_t)(sizeof(fake_tracks) / sizeof(fake_tracks[0])); }
bool tracklog_track_info(uint8_t index, tracklog_track_t *info)
{
	if(index >= tracklog_track_count()) {
		return false;
	}
	*info = fake_tracks[index];
	info->recording = info->recording && fake_track_recording;
	return true;
}
