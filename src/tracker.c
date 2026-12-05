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

#include <math.h>
#include <string.h>

#include <app_timer.h>

#define NRF_LOG_MODULE_NAME tracker
#include <nrf_log.h>
NRF_LOG_MODULE_REGISTER();

#include "lora.h"
#include "time_base.h"
#include "utils.h"

#include "beacon.h"
#include "tracker.h"

// minimum time between two transmissions
#define MIN_TX_INTERVAL_MS      15000 // milliseconds

// when a position report is due: see beacon.h (standard rules, SmartBeaconing
// or a fixed interval, set with SETTINGS_ID_BEACONING)
static beacon_config_t m_beacon_cfg;
static bool            m_beacon_cfg_set = false; // the stored setting may be loaded before tracker_init()
static beacon_state_t  m_beacon;

static uint64_t m_last_tx_time = 0;
static uint64_t m_last_wx_time = 0;
static bool     m_force_wx = false; // "send position now": the weather report goes out too

static uint32_t m_tx_counter = 0;

static tracker_callback m_callback;

ret_code_t tracker_init(tracker_callback callback)
{
	m_callback = callback;
	if(!m_beacon_cfg_set) {
		beacon_config_default(&m_beacon_cfg);
	}

	return NRF_SUCCESS;
}


bool tracker_set_beaconing(const uint8_t *data, size_t len)
{
	beacon_config_t cfg;

	if(!beacon_config_decode(&cfg, data, len)) {
		return false;
	}

	m_beacon_cfg = cfg;
	m_beacon_cfg_set = true;
	NRF_LOG_INFO("beaconing: mode %d, weather every %d min", cfg.mode, cfg.wx_interval_min);
	return true;
}


bool tracker_beaconing_follow_symbol(char table, char symbol)
{
	beacon_preset_t preset = beacon_preset_for_symbol(table, symbol);
	if(preset == BEACON_PRESET_NONE) {
		return false;
	}

	uint8_t before[BEACON_CONFIG_LEN], after[BEACON_CONFIG_LEN];
	beacon_config_encode(&m_beacon_cfg, before);
	beacon_apply_preset(&m_beacon_cfg, preset);
	beacon_config_encode(&m_beacon_cfg, after);

	NRF_LOG_INFO("beaconing: preset %d for symbol %c%c", preset, table, symbol);
	return memcmp(before, after, sizeof(before)) != 0;
}


void tracker_get_beaconing(uint8_t *data)
{
	if(!m_beacon_cfg_set && !m_callback) {
		beacon_config_default(&m_beacon_cfg); // before tracker_init()
	}
	beacon_config_encode(&m_beacon_cfg, data);
}


ret_code_t tracker_run(const nmea_data_t *data, aprs_args_t *args)
{
	uint8_t message[APRS_MAX_FRAME_LEN];
	size_t  frame_len;

	uint64_t now = time_base_get();

	if((now - m_last_tx_time) < MIN_TX_INTERVAL_MS) {
		// do not transmit too often
		return NRF_ERROR_BUSY;
	}

	// weather packet handling
	if(args->transmit_env_data && (m_force_wx || (now - m_last_wx_time) >= beacon_wx_interval_ms(&m_beacon_cfg))) {
		NRF_LOG_INFO("transmitting WX data");
		frame_len = aprs_build_frame(message, args, APRS_PACKET_TYPE_WX);

		if(frame_len) {
			NRF_LOG_INFO("Generated WX frame:");
			NRF_LOG_HEXDUMP_INFO(message, frame_len);

			lora_send_packet(message, frame_len);

			m_last_tx_time = now;
			m_last_wx_time = now;
			m_force_wx = false;

			m_callback(TRACKER_EVT_TRANSMISSION_STARTED);
		} else {
			NRF_LOG_ERROR("APRS frame generation failed!");
		}
	}

	// remaining handling below is for position packets

	if(!data->pos_valid) {
		// do not transmit invalid positions
		return NRF_ERROR_INVALID_DATA;
	}

	beacon_fix_t fix = {
		.lat = data->lat,
		.lon = data->lon,
		.speed_heading_valid = data->speed_heading_valid,
		.speed_mps = data->speed,
		.heading_deg = data->heading,
	};

	beacon_reason_t reason = beacon_position_due(&m_beacon_cfg, &m_beacon, &fix, now);
	bool do_tx = (reason != BEACON_NONE);

	if(do_tx) {
		NRF_LOG_INFO("position report: %s", beacon_reason_name(reason));

		beacon_position_sent(&m_beacon, &fix, now);
		m_last_tx_time = now;

		// generate a new APRS packet
		aprs_update_pos_time(data->lat, data->lon, data->altitude, now / 1000);

		args->frame_id = ++m_tx_counter;
		frame_len = aprs_build_frame(message, args, APRS_PACKET_TYPE_POSITION);

		if(frame_len) {
			NRF_LOG_INFO("Generated frame:");
			NRF_LOG_HEXDUMP_INFO(message, frame_len);

			lora_send_packet(message, frame_len);

			m_callback(TRACKER_EVT_TRANSMISSION_STARTED);
		} else {
			NRF_LOG_ERROR("APRS frame generation failed!");
		}
	}

	return NRF_SUCCESS;
}


void tracker_force_tx(void)
{
	// the next valid fix is reported at once, without waiting for the minimum interval
	m_last_tx_time = 0;
	m_beacon.force = true;
}


void tracker_beacon_now(void)
{
	tracker_force_tx();
	m_force_wx = true;
}


uint32_t tracker_get_tx_counter(void)
{
	return m_tx_counter;
}


void tracker_reset_tx_counter(void)
{
	m_tx_counter = 0;
}
