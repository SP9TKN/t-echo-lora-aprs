/**
 * Copyright (c) 2014 - 2021, Nordic Semiconductor ASA
 *
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without modification,
 * are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this
 *    list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form, except as embedded into a Nordic
 *    Semiconductor ASA integrated circuit in a product or a software update for
 *    such product, must reproduce the above copyright notice, this list of
 *    conditions and the following disclaimer in the documentation and/or other
 *    materials provided with the distribution.
 *
 * 3. Neither the name of Nordic Semiconductor ASA nor the names of its
 *    contributors may be used to endorse or promote products derived from this
 *    software without specific prior written permission.
 *
 * 4. This software, with or without modification, must only be used with a
 *    Nordic Semiconductor ASA integrated circuit.
 *
 * 5. Any software provided in binary form under this license must not be reverse
 *    engineered, decompiled, modified and/or disassembled.
 *
 * THIS SOFTWARE IS PROVIDED BY NORDIC SEMICONDUCTOR ASA "AS IS" AND ANY EXPRESS
 * OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY, NONINFRINGEMENT, AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL NORDIC SEMICONDUCTOR ASA OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE
 * GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT
 * OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 */
/** @file
 *
 * @author Thomas Kolb <cfr34k-git@tkolb.de>
 * @date   2022-06-08
 * @brief Main file for the T-Echo LoRa-APRS tracker firmware.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include "nrf_delay.h"

#include "app_button.h"
#include "bsp.h"
#include "ble_types.h"
#include "nordic_common.h"
#include "nrf.h"
#include "app_error.h"
#include "ble.h"
#include "ble_hci.h"
#include "ble_bas.h"
#include "ble_srv_common.h"
#include "ble_advdata.h"
#include "ble_advertising.h"
#include "ble_conn_params.h"
#include "nrf_gpio.h"
#include "nrf_sdh.h"
#include "nrf_sdh_soc.h"
#include "nrf_sdh_ble.h"
#include "app_timer.h"
#include "fds.h"
#include "peer_manager.h"
#include "peer_manager_handler.h"
#include "sensorsim.h"
#include "ble_conn_state.h"
#include "nrf_ble_gatt.h"
#include "nrf_ble_qwr.h"
#include "nrf_pwr_mgmt.h"

#include "nrf_log.h"
#include "nrf_log_ctrl.h"
#include "nrf_log_default_backends.h"

#include "lns_wrap.h"
#include "aprs_service.h"

#include "pinout.h"
#include "time_base.h"
#include "wall_clock.h"
#include "epaper.h"
#include "gps.h"
#include "lora.h"
#include "voltage_monitor.h"
#include "periph_pwr.h"
#include "leds.h"
#include "buttons.h"
#include "tracker.h"
#include "beacon.h"
#include "utils.h"
#include "settings.h"
#include "menusystem.h"
#include "display.h"
#include "bme280.h"
#include "wx_calib.h"
#include "stations.h"
#include "messages.h"
#include "msglog.h"
#include "tracklog.h"
#include "app_util_platform.h"

#include "aprs.h"

#include "config.h"


#define DEVICE_NAME                     "T-Echo"                                /**< Name of device. Will be included in the advertising data. */
#define MANUFACTURER_NAME               "HW: Lilygo / FW: cfr34k"               /**< Manufacturer. Will be passed to Device Information Service. */
#define APP_ADV_INTERVAL                300                                     /**< The advertising interval (in units of 0.625 ms. This value corresponds to 187.5 ms). */
#define APP_ADV_DURATION                18000                                   /**< The advertising duration (180 seconds) in units of 10 milliseconds. */
#define APP_ADV_INTERVAL_SLOW           1600                                    /**< The advertising interval (in units of 0.625 ms. This value corresponds to 1 second). */

#define APP_ADV_DURATION_SLOW           0                                       /**< The slow advertising duration (forever) in units of 10 milliseconds. */
#define APP_BLE_OBSERVER_PRIO           3                                       /**< Application's BLE observer priority. You shouldn't need to modify this value. */
#define APP_BLE_CONN_CFG_TAG            1                                       /**< A tag identifying the SoftDevice BLE configuration. */

#define MIN_CONN_INTERVAL               MSEC_TO_UNITS(100, UNIT_1_25_MS)        /**< Minimum acceptable connection interval (0.1 seconds). */
#define MAX_CONN_INTERVAL               MSEC_TO_UNITS(200, UNIT_1_25_MS)        /**< Maximum acceptable connection interval (0.2 second). */
#define SLAVE_LATENCY                   0                                       /**< Slave latency. */
#define CONN_SUP_TIMEOUT                MSEC_TO_UNITS(4000, UNIT_10_MS)         /**< Connection supervisory timeout (4 seconds). */

#define FIRST_CONN_PARAMS_UPDATE_DELAY  APP_TIMER_TICKS(5000)                   /**< Time from initiating event (connect or start of notification) to first time sd_ble_gap_conn_param_update is called (5 seconds). */
#define NEXT_CONN_PARAMS_UPDATE_DELAY   APP_TIMER_TICKS(30000)                  /**< Time between each call to sd_ble_gap_conn_param_update after the first call (30 seconds). */
#define MAX_CONN_PARAMS_UPDATE_COUNT    3                                       /**< Number of attempts before giving up the connection parameter negotiation. */

#define SEC_PARAM_BOND                  1                                       /**< Perform bonding. */
#define SEC_PARAM_MITM                  0                                       /**< Man In The Middle protection not required. */
#define SEC_PARAM_LESC                  0                                       /**< LE Secure Connections not enabled. */
#define SEC_PARAM_KEYPRESS              0                                       /**< Keypress notifications not enabled. */
#define SEC_PARAM_IO_CAPABILITIES       BLE_GAP_IO_CAPS_DISPLAY_ONLY            /**< Only display, no keyboard. */
#define SEC_PARAM_OOB                   0                                       /**< Out Of Band data not available. */
#define SEC_PARAM_MIN_KEY_SIZE          7                                       /**< Minimum encryption key size. */
#define SEC_PARAM_MAX_KEY_SIZE          16                                      /**< Maximum encryption key size. */

#define DEAD_BEEF                       0xDEADBEEF                              /**< Value used as error code on stack dump, can be used to identify stack location on stack unwind. */

#define VOLTAGE_MONITOR_INTERVAL_IDLE        3600   // seconds
#define VOLTAGE_MONITOR_INTERVAL_ACTIVE        60   // seconds

#define SHUTDOWN_FLAG_INITIATED (1 << 0)
#define SHUTDOWN_FLAG_DISPLAY_LOCKED (1 << 1)
#define SHUTDOWN_FLAG_DISPLAY_CLEARED (1 << 2)
#define SHUTDOWN_FLAG_LORA_OFF (1 << 3)

#define SHUTDOWN_FLAG_ALL_SET 0x0F

NRF_BLE_GATT_DEF(m_gatt);                                                       /**< GATT module instance. */
NRF_BLE_QWR_DEF(m_qwr);                                                         /**< Context for the Queued Write module.*/
BLE_ADVERTISING_DEF(m_advertising);                                             /**< Advertising module instance. */

APP_TIMER_DEF(m_backlight_timer);
APP_TIMER_DEF(m_lowspeed_tick_timer);
APP_TIMER_DEF(m_startup_timer);
APP_TIMER_DEF(m_messages_timer);

static uint16_t m_conn_handle = BLE_CONN_HANDLE_INVALID;                        /**< Handle of the current connection. */

static bool m_epaper_update_requested = false;                                  /**< If set to true, the e-paper display will be redrawn ASAP from the main loop. */
static bool m_epaper_force_full_refresh = false;                                /**< e-Paper needs a full refresh from time to time to get rid of ghosting. */

static bool m_bme280_updated = false;
static uint64_t m_bme280_next_readout_time = 0;
static bool m_bme280_has_readout = false;          /**< At least one readout completed since reset. */
static uint64_t m_bme280_last_readout_time = 0;    /**< time_base_get() of the last completed readout. */

uint8_t  m_bat_percent;
uint16_t m_bat_millivolt;

nmea_data_t m_nmea_data;
bool m_nmea_has_position = false;

#define DISP_CYCLE_FIRST   DISP_STATE_GPS
#define DISP_CYCLE_LAST    DISP_STATE_MESSAGES

display_state_t m_display_state = DISP_STATE_STARTUP;
display_state_t m_prev_display_state = DISP_CYCLE_FIRST;
uint8_t         m_display_rx_index = 0;
uint8_t         m_display_msg_page = 0; // page of the messages screen (4 messages each)

aprs_rx_raw_data_t m_last_undecodable_data;
uint64_t m_last_undecodable_timestamp;

bool m_lora_rx_busy = false;
bool m_lora_tx_busy = false;

bool m_lora_rx_active = false;
bool m_tracker_active = false;
bool m_gnss_keep_active = false;
uint8_t m_backlight_mode = 0;    // display light: 0 auto (3 s after a button), 1 always on, 2 off (SETTINGS_ID_BACKLIGHT, menu Settings -> Light)
bool m_ble_enabled = true;        // Bluetooth on/off (menu Settings -> Bluetooth), APRS_FLAG_STARTUP_BLE_OFF

/* Optional built-in BME280 calibration for one specific T-Echo: if src/owner_config.h
 * exists (it is not part of the repository), it defines OWNER_DEVICEADDR0 (FICR
 * DEVICEADDR[0] of that T-Echo) and OWNER_CALIB (a table in the wx_calib.h format).
 * The table is applied and stored once, only on that T-Echo and only if it has no
 * table yet. */
#if defined(__has_include)
#if __has_include("owner_config.h")
#include "owner_config.h"
#define HAVE_OWNER_CALIB 1
#endif
#endif

static bool m_store_pl_mod = false;      // store the Polish modulation (migration from the "Poland" v1.1 build)
static bool m_store_owner_calib = false; // store the built-in calibration table (owner_config.h)

static volatile bool m_messages_tick = false; // set once per second by m_messages_timer

// Messages are kept in the flash log (msglog.c). Firmware from before the log
// saved up to 8 messages in the settings record SETTINGS_ID_MESSAGES: they are
// taken over once and that record is deleted afterwards.
static uint8_t  m_msg_saved[MESSAGES_SAVE_MAX_LEN + 3];   // the old record
static size_t   m_msg_saved_len = 0;
static bool     m_msg_restore_pending = false; // old record read, take it over after the log is loaded
static bool     m_msg_initialized = false;     // messages_init() and msglog_init() done
static bool     m_msg_old_record = false;      // the old record still has to be deleted
static uint64_t m_shutdown_start = 0;          // shutdown: wait (up to 5 s) until the log is written
static bool m_bootloader_requested = false;   // restart into the UF2 bootloader once the display shows the hint
static uint64_t m_bootloader_request_time = 0;
static bool m_msg_rx_hold = false;            // receiver switched on only to catch message acks

// Track log (tracklog.c): commands from Bluetooth (SETTINGS_VIRTUAL_ID_TRACK) and the menu
#define TRACK_CMD_START    1
#define TRACK_CMD_STOP     2
#define TRACK_CMD_DELETE   3      // all tracks
#define TRACK_CMD_DELETE_ONE 4    // one track (its id)
#define TRACK_LIST_MAX     10     // tracks per Bluetooth answer: 1 + 3 + 10 * 24 = 244 bytes
#define HEARD_LIST_MAX     3      // heard stations per Bluetooth answer: 1 + 3 + 3 * 80 = 244 bytes
#define HEARD_ENTRY_LEN    80     // see SETTINGS_VIRTUAL_ID_HEARD
#define TRACK_CHUNK_MAX    14     // records per Bluetooth answer: 1 + 9 + 14 * 16 = 234 bytes (ATT MTU 247)
static bool     m_track_fast_conn = false;    // short connection interval requested for a track download
static bool     m_track_fast_refused = false; // the phone did not take it (until the next connection)
static volatile uint64_t m_track_dl_time = 0; // time of the last download request

static void gnss_power_update(void);

char m_passkey[6];

static uint8_t m_shutdown_flags = 0x0;


BLE_BAS_DEF(m_ble_bas); // battery service

APRS_SERVICE_DEF(m_aprs_service);

// YOUR_JOB: Use UUIDs for service(s) used in your application.
static ble_uuid_t m_adv_uuids[] =                                               /**< Universally unique service identifiers. */
{
	{BLE_UUID_DEVICE_INFORMATION_SERVICE, BLE_UUID_TYPE_BLE}
};


static void advertising_start(bool erase_bonds);
static void cb_menusystem(menusystem_evt_t evt, const menusystem_evt_data_t *data);


/**@brief Callback function for asserts in the SoftDevice.
 *
 * @details This function will be called in case of an assert in the SoftDevice.
 *
 * @warning This handler is an example only and does not fit a final product. You need to analyze
 *          how your product is supposed to react in case of Assert.
 * @warning On assert from the SoftDevice, the system can only recover on reset.
 *
 * @param[in] line_num   Line number of the failing ASSERT call.
 * @param[in] file_name  File name of the failing ASSERT call.
 */
void assert_nrf_callback(uint16_t line_num, const uint8_t * p_file_name)
{
	app_error_handler(DEAD_BEEF, line_num, p_file_name);
}


/**@brief Function for handling Peer Manager events.
 *
 * @param[in] p_evt  Peer Manager event.
 */
static void pm_evt_handler(pm_evt_t const * p_evt)
{
	pm_handler_on_pm_evt(p_evt);
	pm_handler_disconnect_on_sec_failure(p_evt);
	pm_handler_flash_clean(p_evt);

	switch (p_evt->evt_id)
	{
		case PM_EVT_PEERS_DELETE_SUCCEEDED:
			advertising_start(false);
			break;

		default:
			break;
	}
}


/**@brief Timeout handler for the LED backlight.
 */
static void cb_backlight_timer(void *arg)
{
	led_off(LED_EPAPER_BACKLIGHT);
}


/**@brief Apply the light mode right away: off, always on, or auto (on for 3 s, then
 * again after every button event, see cb_buttons()). */
static void backlight_apply(void)
{
	APP_ERROR_CHECK(app_timer_stop(m_backlight_timer));
	if(m_backlight_mode == 2) {
		led_off(LED_EPAPER_BACKLIGHT);
	} else {
		led_on(LED_EPAPER_BACKLIGHT);
		if(m_backlight_mode == 0) {
			APP_ERROR_CHECK(app_timer_start(m_backlight_timer, APP_TIMER_TICKS(3000), NULL));
		}
	}
}


void readout_bme280_if_already_powered(void)
{
	uint64_t now = time_base_get();

	if(bme280_is_ready()
			&& periph_pwr_is_activity_power_already_available(PERIPH_PWR_FLAG_BME280)
			&& (now >= m_bme280_next_readout_time)) {
		APP_ERROR_CHECK(bme280_start_readout());
		m_bme280_next_readout_time = now + 15000; // only refresh once per minute
	}
}


/**@brief Timeout handler for low-frequency background jobs
 *
 * This timer handles various background jobs that are executed at very low
 * rate. The timer is executed every 15 seconds.
 *
 * Currently implemented jobs are:
 *
 * - Trigger a full e-Paper refresh every 1 hour.
 * - Trigger a BME280 readout every tick, but only if it is powered already.
 * - Update the display on every tick, but only if it is powered already.
 */
static void cb_lowspeed_tick_timer(void *arg)
{
	static uint32_t tick_count = 1;

	readout_bme280_if_already_powered();

	if(tick_count % 240 == 0) {
		m_epaper_force_full_refresh = true;
		m_epaper_update_requested = true;
	}

	// refresh epaper if power is on anyways
	if(periph_pwr_is_activity_power_already_available(PERIPH_PWR_FLAG_EPAPER_UPDATE)) {
		m_epaper_update_requested = true;
	}

	tick_count++;
}


/**@brief Startup timer.
 * @details
 * Clears the startup screen and starts delayed actions.
 */
static void cb_startup_timer(void *arg)
{
	m_display_state = DISP_CYCLE_FIRST;
	m_epaper_update_requested = true;
}


/**@brief Message timer: (re)transmissions and acks are handled in the main loop.
 */
static void cb_messages_timer(void *arg)
{
	m_messages_tick = true;
}


/**@brief Function for the Timer initialization.
 *
 * @details Initializes the timer module. This creates and starts application timers.
 */
static void timers_init(void)
{
	// Initialize timer module.
	ret_code_t err_code = app_timer_init();
	APP_ERROR_CHECK(err_code);

	// Create timers.

	err_code = app_timer_create(&m_backlight_timer, APP_TIMER_MODE_SINGLE_SHOT, cb_backlight_timer);
	APP_ERROR_CHECK(err_code);

	err_code = app_timer_create(&m_lowspeed_tick_timer, APP_TIMER_MODE_REPEATED, cb_lowspeed_tick_timer);
	APP_ERROR_CHECK(err_code);

	err_code = app_timer_create(&m_startup_timer, APP_TIMER_MODE_SINGLE_SHOT, cb_startup_timer);
	APP_ERROR_CHECK(err_code);

	err_code = app_timer_create(&m_messages_timer, APP_TIMER_MODE_REPEATED, cb_messages_timer);
	APP_ERROR_CHECK(err_code);
}


/**@brief Set device name.
 */
static void gap_update_device_name(void)
{
	ret_code_t              err_code;
	ble_gap_conn_sec_mode_t sec_mode;

	char devname[BLE_GAP_DEVNAME_DEFAULT_LEN + 1];

	strcpy(devname, DEVICE_NAME);
	strcat(devname, " ");

	size_t len = strlen(devname);
	aprs_get_source(devname + len, sizeof(devname) - len - 1);

	BLE_GAP_CONN_SEC_MODE_SET_NO_ACCESS(&sec_mode);

	err_code = sd_ble_gap_device_name_set(&sec_mode,
			(const uint8_t *)devname,
			strlen(devname));
	APP_ERROR_CHECK(err_code);
}


/**@brief Function for the GAP initialization.
 *
 * @details This function sets up all the necessary GAP (Generic Access Profile) parameters of the
 *          device including the device name, appearance, and the preferred connection parameters.
 */
static void gap_params_init(void)
{
	ret_code_t              err_code;
	ble_gap_conn_params_t   gap_conn_params;

	gap_update_device_name();

	memset(&gap_conn_params, 0, sizeof(gap_conn_params));

	gap_conn_params.min_conn_interval = MIN_CONN_INTERVAL;
	gap_conn_params.max_conn_interval = MAX_CONN_INTERVAL;
	gap_conn_params.slave_latency     = SLAVE_LATENCY;
	gap_conn_params.conn_sup_timeout  = CONN_SUP_TIMEOUT;

	err_code = sd_ble_gap_ppcp_set(&gap_conn_params);
	APP_ERROR_CHECK(err_code);
}


/**@brief Function for initializing the GATT module.
*/
static void gatt_init(void)
{
	ret_code_t err_code = nrf_ble_gatt_init(&m_gatt, NULL);
	APP_ERROR_CHECK(err_code);
}


/**@brief Function for handling Queued Write Module errors.
 *
 * @details A pointer to this function will be passed to each service which may need to inform the
 *          application about an error.
 *
 * @param[in]   nrf_error   Error code containing information about what went wrong.
 */
static void nrf_qwr_error_handler(uint32_t nrf_error)
{
	APP_ERROR_HANDLER(nrf_error);
}


static void notify_current_setting_value(settings_id_t id, bool op_success)
{
	uint8_t value[256];
	size_t value_len = sizeof(value);

	ret_code_t err_code = settings_query(id, value, &value_len);

	if(err_code == NRF_SUCCESS) {
		aprs_service_notify_setting(
				&m_aprs_service, m_conn_handle,
				id, op_success, value, (uint16_t)value_len);
	} else {
		// setting could not be retrieved
		aprs_service_notify_setting(
				&m_aprs_service, m_conn_handle,
				id, false, NULL, 0);
	}
}


static void put_u16_le(uint8_t *p, uint16_t v)
{
	p[0] = v & 0xFF;
	p[1] = v >> 8;
}


static void put_u32_le(uint8_t *p, uint32_t v)
{
	for(uint8_t k = 0; k < 4; k++) {
		p[k] = (v >> (8 * k)) & 0xFF;
	}
}


static int32_t round_clamp(float v, int32_t lo, int32_t hi)
{
	if(!(v == v)) { // NaN
		return 0;
	}
	v += (v >= 0.0f) ? 0.5f : -0.5f;
	if(v <= (float)lo) {
		return lo;
	}
	if(v >= (float)hi) {
		return hi;
	}
	return (int32_t)v;
}


/* One heard station for SETTINGS_VIRTUAL_ID_HEARD (layout in settings.h). */
static void heard_entry_bytes(const station_t *st, uint64_t now, uint8_t *p)
{
	memset(p, 0, HEARD_ENTRY_LEN);
	strncpy((char *)p, st->call, 10);
	put_u32_le(p + 10, st->heard_unix);
	uint64_t age_s = (now >= st->heard_ms) ? (now - st->heard_ms) / 1000u : 0;
	put_u32_le(p + 14, (age_s > 0xFFFFFFFEu) ? 0xFFFFFFFEu : (uint32_t)age_s);
	put_u16_le(p + 18, st->frames);
	p[20] = (uint8_t)(int8_t)round_clamp(st->rssi, -128, 127);
	p[21] = (uint8_t)(int8_t)round_clamp(st->snr * 4.0f, -128, 127);

	int32_t lat = INT32_MIN, lon = INT32_MIN;
	int16_t alt = INT16_MIN;
	uint32_t dist = 0xFFFFFFFFu;
	uint16_t bearing = 0xFFFF;
	if(st->has_pos) {
		lat = round_clamp(st->lat * 1e7f, -900000000, 900000000);
		lon = round_clamp(st->lon * 1e7f, -1800000000, 1800000000);
		if(st->alt != 0.0f) { // 0: the frame had no altitude
			alt = (int16_t)round_clamp(st->alt, -32767, 32767);
		}
		if(m_nmea_data.pos_valid) {
			float d = great_circle_distance_m(m_nmea_data.lat, m_nmea_data.lon, st->lat, st->lon);
			dist = (uint32_t)round_clamp(d, 0, 0x7FFFFFFF);
			bearing = (uint16_t)(round_clamp(direction_angle(m_nmea_data.lat, m_nmea_data.lon, st->lat, st->lon), 0, 360) % 360);
		}
	}
	put_u32_le(p + 22, (uint32_t)lat);
	put_u32_le(p + 26, (uint32_t)lon);
	put_u16_le(p + 30, (uint16_t)alt);
	p[32] = (uint8_t)st->table;
	p[33] = (uint8_t)st->symbol;
	put_u32_le(p + 34, dist);
	put_u16_le(p + 38, bearing);
	strncpy((char *)p + 40, st->via, 12);
	strncpy((char *)p + 52, st->comment, 28);
}


static void put_f32(uint8_t *p, float v)
{
	memcpy(p, &v, sizeof(v)); // nRF52 is little endian
}


/**@brief Send the latest raw and corrected BME280 values (see SETTINGS_VIRTUAL_ID_WX_LIVE). */
static void notify_wx_live(void)
{
	uint8_t value[33];
	memset(value, 0, sizeof(value));

	// keep the values fresh while a client is watching (rate-limited, only if powered)
	readout_bme280_if_already_powered();

	bool present = bme280_is_present();

	value[0] = (present ? 0x01 : 0)
		| (m_bme280_has_readout ? 0x02 : 0)
		| (wx_calib_is_active() ? 0x04 : 0)
		| (m_tracker_active ? 0x08 : 0)
		| (wx_calib_is_heating() ? 0x10 : 0);

	value[1] = SETTINGS_WX_LIVE_CAP_TIMEZONE | SETTINGS_WX_LIVE_CAP_GNSS_KEEP
		| SETTINGS_WX_LIVE_CAP_COMMENT | SETTINGS_WX_LIVE_CAP_HEATING
		| SETTINGS_WX_LIVE_CAP_MESSAGES | SETTINGS_WX_LIVE_CAP_CIRCLES
		| SETTINGS_WX_LIVE_CAP_UNITS | SETTINGS_WX_LIVE_CAP_FIRMWARE;

	// warm-up level of the heating model (one value for the corrections and the client)
	float heat_level = wx_calib_heat_level(time_base_get());
	uint16_t level = (uint16_t)(heat_level * 10000.0f + 0.5f);
	value[2] = level & 0xFF;
	value[3] = level >> 8;

	uint32_t age_ms = 0xFFFFFFFF;

	if(present && m_bme280_has_readout) {
		float t_raw  = bme280_get_temperature();
		float rh_raw = bme280_get_humidity();
		float p_raw  = bme280_get_pressure();
		float t, rh, p;

		wx_calib_apply_level(heat_level, t_raw, rh_raw, p_raw, &t, &rh, &p);

		put_f32(value +  4, t_raw);
		put_f32(value +  8, rh_raw);
		put_f32(value + 12, p_raw);
		put_f32(value + 16, t);
		put_f32(value + 20, rh);
		put_f32(value + 24, p);

		uint64_t age = time_base_get() - m_bme280_last_readout_time;
		age_ms = (age > 0xFFFFFFFE) ? 0xFFFFFFFE : (uint32_t)age;
	}

	memcpy(value + 28, &age_ms, sizeof(age_ms));

	value[32] = SETTINGS_WX_LIVE_CAP2_BEACONING | SETTINGS_WX_LIVE_CAP2_APPLY_NOW | SETTINGS_WX_LIVE_CAP2_BEACON_NOW
		| SETTINGS_WX_LIVE_CAP2_INVERT | SETTINGS_WX_LIVE_CAP2_TRACK
		| SETTINGS_WX_LIVE_CAP2_BACKLIGHT | SETTINGS_WX_LIVE_CAP2_HEARD;

	aprs_service_notify_setting(&m_aprs_service, m_conn_handle,
			SETTINGS_VIRTUAL_ID_WX_LIVE, true, value, sizeof(value));
}


/* ---------- APRS messages: radio interface, BLE access, periodic processing ---------- */

static void msg_io_get_own_call(char *buf, size_t buf_len)
{
	if(aprs_can_build_frame()) {
		aprs_get_source(buf, buf_len);
	} else {
		buf[0] = '\0';
	}
}


static ret_code_t msg_io_transmit(const char *addressee, const char *text, const char *msgno)
{
	// only SHUTDOWN_FLAG_INITIATED means "shutting down": the other bits (e.g.
	// SHUTDOWN_FLAG_DISPLAY_LOCKED) are also set during normal operation
	if((m_shutdown_flags & SHUTDOWN_FLAG_INITIATED) != 0) {
		return NRF_ERROR_INVALID_STATE;
	}

	uint8_t frame[APRS_MAX_FRAME_LEN];
	size_t len = aprs_build_message_frame(frame, addressee, text, msgno);
	if(len == 0 || len > 255) {
		return NRF_ERROR_INTERNAL;
	}

	return lora_send_packet(frame, (uint8_t)len);
}


static bool msg_io_get_unix_time(uint32_t *unix_time)
{
	if(!wall_clock_is_valid()) {
		return false;
	}

	*unix_time = (uint32_t)wall_clock_get_unix();
	return true;
}


static const messages_io_t m_messages_io = {
	.get_own_call  = msg_io_get_own_call,
	.transmit      = msg_io_transmit,
	.get_unix_time = msg_io_get_unix_time,
};


/* Random start for the APRS message numbers, so numbers are not reused after a restart. */
static uint32_t message_number_seed(void)
{
	uint32_t seed = 0;

	// Right after the SoftDevice starts its random pool can still be empty, and
	// the fallback below is the same after every start: wait up to 100 ms.
	for(uint8_t i = 0; i < 100; i++) {
		uint8_t available = 0;
		if(sd_rand_application_bytes_available_get(&available) == NRF_SUCCESS && available >= sizeof(seed)
				&& sd_rand_application_vector_get((uint8_t*)&seed, sizeof(seed)) == NRF_SUCCESS) {
			return seed;
		}
		nrf_delay_ms(1);
	}

	return NRF_FICR->DEVICEADDR[0] ^ app_timer_cnt_get();
}


static void notify_messages_summary(void)
{
	uint8_t value[8];
	uint32_t changes = messages_change_count();
	char own_call[16];

	msg_io_get_own_call(own_call, sizeof(own_call));

	value[0] = messages_count();
	value[1] = messages_pending_count();
	memcpy(value + 2, &changes, sizeof(changes));
	value[6] = (m_lora_rx_active ? 0x01 : 0) | (m_msg_rx_hold ? 0x02 : 0) | (own_call[0] ? 0x04 : 0);
	value[7] = 0;

	aprs_service_notify_setting(&m_aprs_service, m_conn_handle,
			SETTINGS_VIRTUAL_ID_MESSAGES, true, value, sizeof(value));
}


static void notify_message_entry(uint8_t index)
{
	const message_t *m = messages_get(index);
	if(!m) {
		aprs_service_notify_setting(&m_aprs_service, m_conn_handle,
				SETTINGS_VIRTUAL_ID_MESSAGES, false, NULL, 0);
		return;
	}

	uint8_t value[14 + sizeof(m->peer) + sizeof(m->msgno) + sizeof(m->text)];
	size_t len = 0;

	value[len++] = messages_count();
	value[len++] = index;
	memcpy(value + len, &m->seq, 4);
	len += 4;
	value[len++] = m->dir;
	value[len++] = m->state;
	value[len++] = m->tries;
	value[len++] = m->time_valid ? 0x01 : 0;
	memcpy(value + len, &m->time, 4);
	len += 4;

	const char *strings[3] = {m->peer, m->msgno, m->text};
	for(uint8_t i = 0; i < 3; i++) {
		size_t n = strlen(strings[i]) + 1;
		memcpy(value + len, strings[i], n);
		len += n;
	}

	aprs_service_notify_setting(&m_aprs_service, m_conn_handle,
			SETTINGS_VIRTUAL_ID_MESSAGES, true, value, (uint16_t)len);
}


static void notify_receiver_state(void)
{
	uint8_t value = m_lora_rx_active ? 1 : 0;

	aprs_service_notify_setting(&m_aprs_service, m_conn_handle,
			SETTINGS_VIRTUAL_ID_RECEIVER, true, &value, 1);
}


static uint32_t get_u32_le(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}


/* Track log status for the BLE client (see tracklog_status()). */
static void notify_track_status(bool success)
{
	uint8_t value[TRACKLOG_STATUS_LEN];

	tracklog_status(value, m_nmea_data.pos_valid);
	aprs_service_notify_setting(&m_aprs_service, m_conn_handle,
			SETTINGS_VIRTUAL_ID_TRACK, success, value, sizeof(value));
}


/* Start, stop, delete one track (id) or all. The track log is used from the main
 * loop, Bluetooth and the buttons: each call runs undisturbed. */
static ret_code_t track_command(uint8_t cmd, uint32_t id)
{
	uint32_t now = wall_clock_is_valid() ? (uint32_t)wall_clock_get_unix() : 0;
	ret_code_t err;

	CRITICAL_REGION_ENTER();
	switch(cmd) {
		case TRACK_CMD_START:  err = tracklog_start(now); break;
		case TRACK_CMD_STOP:   err = tracklog_stop(now);  break;
		case TRACK_CMD_DELETE: err = tracklog_delete();   break;
		case TRACK_CMD_DELETE_ONE: err = tracklog_delete_track(id); break;
		default:               err = NRF_ERROR_INVALID_PARAM; break;
	}
	CRITICAL_REGION_EXIT();

	gnss_power_update(); // the recording needs the GNSS
	return err;
}


/* Downloading a track: ask the phone for a short connection interval (about ten
 * times faster); back to the normal parameters 3 s after the last request, see
 * track_download_check(). */
static void track_download_activity(void)
{
	m_track_dl_time = time_base_get();

	if(m_track_fast_conn || m_track_fast_refused || m_conn_handle == BLE_CONN_HANDLE_INVALID) {
		return;
	}

	ble_gap_conn_params_t fast = {
		.min_conn_interval = MSEC_TO_UNITS(15, UNIT_1_25_MS),
		.max_conn_interval = MSEC_TO_UNITS(30, UNIT_1_25_MS),
		.slave_latency     = 0,
		.conn_sup_timeout  = CONN_SUP_TIMEOUT,
	};

	if(ble_conn_params_change_conn_params(m_conn_handle, &fast) == NRF_SUCCESS) {
		m_track_fast_conn = true;
	}
}


/* Called once per second: the download is over, back to the normal connection parameters. */
static void track_download_check(void)
{
	if(!m_track_fast_conn || time_base_get() - m_track_dl_time < 3000) {
		return;
	}

	if(m_conn_handle == BLE_CONN_HANDLE_INVALID
			|| ble_conn_params_change_conn_params(m_conn_handle, NULL) != NRF_ERROR_BUSY) {
		m_track_fast_conn = false; // (NRF_ERROR_BUSY: tried again in a second)
	}
}


/* Queue a message from the BLE client: data = "ADDRESSEE\0text". */
static void handle_send_message(const uint8_t *data, size_t len)
{
	char to[MESSAGES_CALL_MAX + 1];
	char text[MESSAGES_TEXT_MAX + 1];
	uint8_t code = 0;

	const uint8_t *sep = memchr(data, '\0', len);
	if(!sep || sep == data || (size_t)(sep - data) > MESSAGES_CALL_MAX) {
		code = 1;
	} else {
		size_t to_len = (size_t)(sep - data);
		memcpy(to, data, to_len);
		to[to_len] = '\0';

		const uint8_t *text_start = sep + 1;
		size_t text_len = len - to_len - 1;
		const uint8_t *text_end = memchr(text_start, '\0', text_len);
		if(text_end) {
			text_len = (size_t)(text_end - text_start);
		}

		if(text_len == 0 || text_len > MESSAGES_TEXT_MAX) {
			code = 2;
		} else {
			memcpy(text, text_start, text_len);
			text[text_len] = '\0';
		}
	}

	uint32_t seq = 0;
	if(code == 0) {
		switch(messages_send(to, text, time_base_get(), &seq)) {
			case NRF_SUCCESS:             break;
			case NRF_ERROR_INVALID_PARAM: code = 1; break;
			case NRF_ERROR_INVALID_DATA:  code = 2; break;
			case NRF_ERROR_INVALID_STATE: code = 3; break;
			case NRF_ERROR_NO_MEM:        code = 4; break;
			default:                      code = 5; break;
		}
	}

	if(code != 0) {
		aprs_service_notify_setting(&m_aprs_service, m_conn_handle,
				SETTINGS_VIRTUAL_ID_SEND_MESSAGE, false, &code, 1);
		return;
	}

	// listen for the ack: the receiver stays on until the message is answered
	if(!m_lora_rx_active) {
		cb_menusystem(MENUSYSTEM_EVT_RX_ENABLE, NULL);
		m_msg_rx_hold = true;
	}

	m_messages_tick = true; // transmit right away

	if(m_display_state == DISP_STATE_MESSAGES) {
		m_display_msg_page = 0;
		m_epaper_update_requested = true;
	}

	aprs_service_notify_setting(&m_aprs_service, m_conn_handle,
			SETTINGS_VIRTUAL_ID_SEND_MESSAGE, true, (const uint8_t*)&seq, sizeof(seq));
}


static void handle_virtual_setting_write(uint8_t id, const uint8_t *data, size_t len)
{
	switch(id) {
		case SETTINGS_VIRTUAL_ID_MESSAGES:
			notify_message_entry(data[0]);
			break;

		case SETTINGS_VIRTUAL_ID_SEND_MESSAGE:
			handle_send_message(data, len);
			break;

		case SETTINGS_VIRTUAL_ID_RECEIVER:
			if(data[0] && !m_lora_rx_active) {
				cb_menusystem(MENUSYSTEM_EVT_RX_ENABLE, NULL);
			} else if(!data[0] && m_lora_rx_active) {
				cb_menusystem(MENUSYSTEM_EVT_RX_DISABLE, NULL);
			}
			notify_receiver_state();
			break;

		case SETTINGS_VIRTUAL_ID_SET_TIME:
			if(len >= 4) {
				uint8_t taken = 0;
				if(!wall_clock_is_valid()) {
					uint32_t t = (uint32_t)data[0] | ((uint32_t)data[1] << 8)
						| ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
					wall_clock_set_unix(t);
					if(wall_clock_is_valid()) {
						messages_fix_times(t, (uint32_t)(time_base_get() / 1000));
						m_epaper_update_requested = true;
						taken = 1;
					}
				}
				aprs_service_notify_setting(&m_aprs_service, m_conn_handle, id, true, &taken, 1);
			} else {
				aprs_service_notify_setting(&m_aprs_service, m_conn_handle, id, false, NULL, 0);
			}
			break;

		case SETTINGS_VIRTUAL_ID_BEACON_NOW:
			if(m_tracker_active) {
				uint8_t queued = m_nmea_data.pos_valid ? 1 : 2; // 1: fix now, 2: waiting for a fix
				tracker_beacon_now();
				aprs_service_notify_setting(&m_aprs_service, m_conn_handle, id, true, &queued, 1);
			} else {
				aprs_service_notify_setting(&m_aprs_service, m_conn_handle, id, false, NULL, 0);
			}
			break;

		case SETTINGS_VIRTUAL_ID_TRACK:
			// [1] start, [2] stop, [3] delete all, [4, uint32 id] delete one track; answer: the status
			if(len >= 1 && data[0] >= TRACK_CMD_START && data[0] <= TRACK_CMD_DELETE) {
				notify_track_status(track_command(data[0], 0) == NRF_SUCCESS);
			} else if(len >= 5 && data[0] == TRACK_CMD_DELETE_ONE) {
				notify_track_status(track_command(TRACK_CMD_DELETE_ONE, get_u32_le(data + 1)) == NRF_SUCCESS);
			} else {
				notify_track_status(false);
			}
			break;

		case SETTINGS_VIRTUAL_ID_HEARD:
			// [first]: answer [stations, first, count n, n entries of HEARD_ENTRY_LEN bytes], newest first
			{
				uint8_t value[3 + HEARD_LIST_MAX * HEARD_ENTRY_LEN];
				uint8_t first = (len >= 1) ? data[0] : 0;
				uint8_t n = 0;
				uint64_t now = time_base_get();

				value[0] = stations_count();
				value[1] = first;
				while(n < HEARD_LIST_MAX && (uint16_t)first + n < stations_count()) {
					heard_entry_bytes(stations_get((uint8_t)(first + n)), now, value + 3 + n * HEARD_ENTRY_LEN);
					n++;
				}
				value[2] = n;
				aprs_service_notify_setting(&m_aprs_service, m_conn_handle, id, true,
						value, (uint16_t)(3 + n * HEARD_ENTRY_LEN));
			}
			break;

		case SETTINGS_VIRTUAL_ID_TRACK_LIST:
			// [first]: answer [tracks, first, count n, n entries of TRACKLOG_INFO_LEN bytes], oldest first
			{
				uint8_t value[3 + TRACK_LIST_MAX * TRACKLOG_INFO_LEN];
				uint8_t first = (len >= 1) ? data[0] : 0;
				uint8_t n = 0;

				value[0] = tracklog_track_count();
				value[1] = first;
				while(n < TRACK_LIST_MAX && tracklog_track_info_bytes((uint8_t)(first + n), value + 3 + n * TRACKLOG_INFO_LEN)) {
					n++;
				}
				value[2] = n;
				aprs_service_notify_setting(&m_aprs_service, m_conn_handle, id, true,
						value, (uint16_t)(3 + n * TRACKLOG_INFO_LEN));
			}
			break;

		case SETTINGS_VIRTUAL_ID_TRACK_DATA:
			// [uint32 track id, uint32 index, (max. records)]: answer [track id, index, count n, n records]
			if(len >= 8) {
				uint8_t value[9 + TRACK_CHUNK_MAX * TRACKLOG_REC_LEN];
				uint32_t track = get_u32_le(data);
				uint32_t index = get_u32_le(data + 4);
				uint8_t max = (len >= 9 && data[8] >= 1 && data[8] < TRACK_CHUNK_MAX) ? data[8] : TRACK_CHUNK_MAX;
				int n = tracklog_read(track, index, value + 9, max);

				memcpy(value, data, 8);
				value[8] = (uint8_t)((n > 0) ? n : 0);
				track_download_activity();
				aprs_service_notify_setting(&m_aprs_service, m_conn_handle, id, n >= 0,
						value, (uint16_t)(9 + value[8] * TRACKLOG_REC_LEN));
			} else {
				aprs_service_notify_setting(&m_aprs_service, m_conn_handle, id, false, NULL, 0);
			}
			break;

		case SETTINGS_VIRTUAL_ID_BOOTLOADER:
			if(data[0] == 0x57) {
				// show the instruction first, then restart (see process_bootloader_request())
				m_display_state = DISP_STATE_BOOTLOADER;
				m_epaper_update_requested = true;
				m_epaper_force_full_refresh = true;
				m_bootloader_requested = true;
				m_bootloader_request_time = time_base_get();
				aprs_service_notify_setting(&m_aprs_service, m_conn_handle, id, true, data, 1);
			} else {
				aprs_service_notify_setting(&m_aprs_service, m_conn_handle, id, false, NULL, 0);
			}
			break;

		default:
			// read-only (e.g. live sensor data) or unknown
			aprs_service_notify_setting(&m_aprs_service, m_conn_handle, id, false, NULL, 0);
			break;
	}
}


/* Restart into the UF2 bootloader (TECHOBOOT drive) after the display shows the
 * instruction (or after 10 s if the display does not finish). */
static void process_bootloader_request(void)
{
	if(!m_bootloader_requested) {
		return;
	}

	bool display_done = !m_epaper_update_requested && !epaper_is_busy();
	if(!display_done && (time_base_get() - m_bootloader_request_time) < 10000) {
		return;
	}

	// 0x57 in GPREGRET: the Adafruit/LilyGO bootloader starts in UF2 (mass storage) mode
	sd_power_gpregret_clr(0, 0xFF);
	sd_power_gpregret_set(0, 0x57);
	NVIC_SystemReset();
}


/* Circles screen: values at the last redraw of that screen. */
static uint64_t m_circles_drawn_time = 0;
static int16_t  m_circles_drawn_heading = -1;  // degrees; -1 = no arrow (standing or no fix)
static float    m_circles_drawn_speed = -1.0f; // m/s; -1 = no valid speed

static int16_t circles_heading_now(void)
{
	if(!m_nmea_data.speed_heading_valid || m_nmea_data.speed < 1.0f) {
		return -1; // below walking speed the heading is noise: no arrow
	}
	return (int16_t)((int)(m_nmea_data.heading + 0.5f) % 360);
}

static void circles_note_drawn(void)
{
	m_circles_drawn_time = time_base_get();
	m_circles_drawn_heading = circles_heading_now();
	m_circles_drawn_speed = m_nmea_data.speed_heading_valid ? m_nmea_data.speed : -1.0f;
}

/* Circles screen: while the GNSS is on, the display is refreshed every 15 s
 * anyway (low-speed tick). Redraw earlier only on a clear change (heading by
 * 15 degrees or more, speed by 3 km/h or more, arrow or speed shown/hidden),
 * and not more often than every 10 s: every e-paper refresh costs energy and
 * adds ghosting. */
static void circles_redraw_check(void)
{
	if(m_display_state != DISP_STATE_CIRCLES || menusystem_is_active() || m_epaper_update_requested) {
		return;
	}

	uint64_t now = time_base_get();
	if(now - m_circles_drawn_time < 10000) {
		return;
	}

	int16_t heading = circles_heading_now();
	float speed = m_nmea_data.speed_heading_valid ? m_nmea_data.speed : -1.0f;
	bool changed = false;

	if((heading < 0) != (m_circles_drawn_heading < 0) || (speed < 0.0f) != (m_circles_drawn_speed < 0.0f)) {
		changed = true;
	} else {
		if(heading >= 0) {
			int diff = heading - m_circles_drawn_heading;
			if(diff < 0) {
				diff = -diff;
			}
			if(diff > 180) {
				diff = 360 - diff;
			}
			if(diff >= 15) {
				changed = true;
			}
		}

		if(speed >= 0.0f && fabsf(speed - m_circles_drawn_speed) >= 3.0f / 3.6f) {
			changed = true;
		}
	}

	// moving: the stations shift even on a constant course (in case the regular refresh is off)
	if(heading >= 0 && now - m_circles_drawn_time >= 30000) {
		changed = true;
	}

	if(changed) {
		m_epaper_update_requested = true;
	}
}


/* The map symbol selects the SmartBeaconing preset; stored as soon as the settings module is free. */
static bool    m_store_beaconing = false;
static uint8_t m_store_beaconing_tries = 0;

static void beaconing_follow_symbol(char table, char symbol)
{
	if(tracker_beaconing_follow_symbol(table, symbol)) {
		m_store_beaconing = true;
		m_store_beaconing_tries = 0;
	}
}

/* Settings that were applied at startup but still have to be stored in flash.
 * Only one write can be pending, so they are written one after another. */
static void process_deferred_stores(void)
{
	static uint8_t attempts = 0;

	// position reports changed by a new map symbol (one write at a time; retried while the symbol is stored)
	if(m_store_beaconing) {
		uint8_t bc[BEACON_CONFIG_LEN];
		tracker_get_beaconing(bc);
		if(settings_write(SETTINGS_ID_BEACONING, bc, sizeof(bc)) == NRF_SUCCESS || ++m_store_beaconing_tries > 100) {
			m_store_beaconing = false;
		}
		return;
	}

	if(!m_store_pl_mod && !m_store_owner_calib) {
		return;
	}

	if(++attempts > 100) {
		// give up (applied in RAM anyway, retried after the next start)
		m_store_pl_mod = false;
		m_store_owner_calib = false;
		return;
	}

	if(m_store_pl_mod) {
		static const uint8_t pl_mod[4] = {9, 0x04, 3, 0};
		if(settings_write(SETTINGS_ID_LORA_MOD_CONFIG, pl_mod, sizeof(pl_mod)) == NRF_SUCCESS) {
			m_store_pl_mod = false;
		}
		return;
	}

#ifdef HAVE_OWNER_CALIB
	if(settings_write(SETTINGS_ID_WX_CALIB, OWNER_CALIB, sizeof(OWNER_CALIB)) == NRF_SUCCESS) {
		m_store_owner_calib = false;
	}
#else
	m_store_owner_calib = false;
#endif
}


/* Messages saved by earlier firmware in the settings record: take them over
 * once the log is loaded (the settings may be read before or after that).
 * They are written to the log and the old record is deleted afterwards. */
static void messages_restore_saved(void)
{
	if(!m_msg_restore_pending || !m_msg_initialized) {
		return;
	}

	m_msg_restore_pending = false;
	if(!messages_restore(m_msg_saved, m_msg_saved_len)) {
		NRF_LOG_WARNING("old saved messages are invalid and were ignored");
	}
	m_msg_old_record = true;
}


/* Long texts on the Messages screen scroll by themselves: after 2 s without a button, one
 * step every 2 s; at the end back to the start. After three passes they stay at the start
 * (the e-paper is not refreshed forever); a button or another screen starts anew. */
static uint8_t m_msg_scroll_idle = 0;    // seconds since the last step, button or screen change
static uint8_t m_msg_scroll_pos = 0;     // display_messages_scroll_set()
static uint8_t m_msg_scroll_passes = 0;

static void msg_scroll_reset(void)
{
	m_msg_scroll_idle = 0;
	m_msg_scroll_passes = 0;
	if(m_msg_scroll_pos != 0) {
		m_msg_scroll_pos = 0;
		display_messages_scroll_set(0);
	}
}

/* Called once per second. */
static void msg_scroll_tick(void)
{
	static display_state_t last_state = DISP_STATE_STARTUP;
	static uint8_t last_page = 0;

	if(m_display_state != last_state || m_display_msg_page != last_page) {
		last_state = m_display_state;
		last_page = m_display_msg_page;
		msg_scroll_reset();
		return;
	}

	if(m_display_state != DISP_STATE_MESSAGES || menusystem_is_active()
			|| !display_messages_scroll_needed() || m_msg_scroll_passes >= 3) {
		return;
	}

	if(++m_msg_scroll_idle < 2) {
		return;
	}
	m_msg_scroll_idle = 0;

	if(display_messages_scroll_at_end()) {
		m_msg_scroll_pos = 0; // back to the start (and a pause there)
		m_msg_scroll_passes++;
	} else {
		m_msg_scroll_pos++;
	}
	display_messages_scroll_set(m_msg_scroll_pos);
	m_epaper_update_requested = true;
}


/* Called once per second from the main loop. */
static void process_messages(void)
{
	if((m_shutdown_flags & SHUTDOWN_FLAG_INITIATED) != 0) {
		msglog_process(); // finish writing the log before switching off
		return;
	}

	msg_scroll_tick();

	uint32_t changes = messages_change_count();
	messages_loop(time_base_get());

	// all messages answered (or given up): the receiver goes off again if it was switched on for the acks
	if(m_msg_rx_hold && !messages_tx_pending()) {
		m_msg_rx_hold = false;
		if(m_lora_rx_active) {
			cb_menusystem(MENUSYSTEM_EVT_RX_DISABLE, NULL);
		}
	}

	if(messages_change_count() != changes && m_display_state == DISP_STATE_MESSAGES) {
		m_epaper_update_requested = true;
	}

	// new messages and final states into the flash log
	msglog_process();

	// a track download is over: normal connection parameters again
	track_download_check();

	// the old settings record is deleted once its messages are in the log
	if(m_msg_old_record && msglog_idle()) {
		if(settings_write(SETTINGS_ID_MESSAGES, NULL, 0) == NRF_SUCCESS) {
			m_msg_old_record = false;
		}
	}
}


static void cb_aprs_service(aprs_service_evt_t *evt)
{
	switch(evt->type)
	{
		case APRS_SERVICE_EVT_MYCALL_CHANGED:
			{
				char mycall[16];

				APP_ERROR_CHECK(aprs_service_get_mycall(&m_aprs_service, mycall, sizeof(mycall)));

				settings_write(SETTINGS_ID_SOURCE_CALL, (const uint8_t *)mycall, strlen(mycall)+1);
				aprs_set_source(mycall);
			}
			break;

		case APRS_SERVICE_EVT_COMMENT_CHANGED:
			{
				char comment[64];

				APP_ERROR_CHECK(aprs_service_get_comment(&m_aprs_service, comment, sizeof(comment)));

				settings_write(SETTINGS_ID_COMMENT, (const uint8_t *)comment, strlen(comment)+1);
				aprs_set_comment(comment);
			}
			break;

		case APRS_SERVICE_EVT_SYMBOL_CHANGED:
			{
				char table, symbol;

				APP_ERROR_CHECK(aprs_service_get_symbol(&m_aprs_service, &table, &symbol));

				// save the new symbol code as last custom symbol code. The
				// SETTINGS_ID_SYMBOL_CODE setting is updated from
				// cb_settings() once this write completes.
				uint8_t buf[2] = {table, symbol};
				settings_write(SETTINGS_ID_LAST_BLE_SYMBOL, buf, sizeof(buf));

				aprs_set_icon(table, symbol);
				beaconing_follow_symbol(table, symbol);
			}
			break;

		case APRS_SERVICE_EVT_SETTING_SELECT:
			if(evt->params.setting.setting_id == SETTINGS_VIRTUAL_ID_WX_LIVE) {
				notify_wx_live();
			} else if(evt->params.setting.setting_id == SETTINGS_VIRTUAL_ID_MESSAGES) {
				notify_messages_summary();
			} else if(evt->params.setting.setting_id == SETTINGS_VIRTUAL_ID_RECEIVER) {
				notify_receiver_state();
			} else if(evt->params.setting.setting_id == SETTINGS_VIRTUAL_ID_TRACK) {
				notify_track_status(true);
			} else if(evt->params.setting.setting_id == SETTINGS_VIRTUAL_ID_VERSION) {
				aprs_service_notify_setting(&m_aprs_service, m_conn_handle,
						SETTINGS_VIRTUAL_ID_VERSION, true, (const uint8_t*)VERSION, (uint16_t)strlen(VERSION));
			} else if(evt->params.setting.setting_id == SETTINGS_ID_BEACONING) {
				// what the tracker really uses (the stored setting, a preset of the map symbol or the defaults)
				uint8_t bc[BEACON_CONFIG_LEN];
				tracker_get_beaconing(bc);
				aprs_service_notify_setting(&m_aprs_service, m_conn_handle, SETTINGS_ID_BEACONING, true, bc, sizeof(bc));
			} else if(evt->params.setting.setting_id == SETTINGS_ID_MESSAGES) {
				// internal record; the messages are read via SETTINGS_VIRTUAL_ID_MESSAGES
				aprs_service_notify_setting(&m_aprs_service, m_conn_handle, SETTINGS_ID_MESSAGES, false, NULL, 0);
			} else {
				notify_current_setting_value(evt->params.setting.setting_id, true);
			}
			break;

		case APRS_SERVICE_EVT_SETTING_WRITE:
			if(evt->params.setting.setting_id >= SETTINGS_VIRTUAL_ID_WX_LIVE) {
				handle_virtual_setting_write(evt->params.setting.setting_id,
						evt->params.setting.data, evt->params.setting.data_len);
				break;
			}

			if(evt->params.setting.setting_id == SETTINGS_ID_MESSAGES) {
				// internal record, not writable via BLE
				aprs_service_notify_setting(&m_aprs_service, m_conn_handle, SETTINGS_ID_MESSAGES, false, NULL, 0);
				break;
			}

			{
				ret_code_t err_code;

				// setting value safeguards
				switch(evt->params.setting.setting_id) {
					case SETTINGS_ID_RF_FREQUENCY:
						{
							// try to apply the frequency for verification
							uint32_t freq_hz = *(uint32_t*)evt->params.setting.data;
							err_code = lora_set_rf_freq(freq_hz);
						}
						break;

					case SETTINGS_ID_SOURCE_CALL:
					case SETTINGS_ID_COMMENT:
						{
							// for string values, ensure there is a nullbyte at the end
							uint16_t lastidx = evt->params.setting.data_len;
							if(lastidx >= sizeof(evt->params.setting.data)) {
								lastidx = sizeof(evt->params.setting.data) - 1;
							}

							evt->params.setting.data[lastidx] = '\0';
							evt->params.setting.data_len = lastidx + 1;
							if(evt->params.setting.setting_id == SETTINGS_ID_COMMENT) {
								aprs_set_comment((const char *)evt->params.setting.data);
							}
							err_code = NRF_SUCCESS;
						}
						break;

					case SETTINGS_ID_APRS_FLAGS:
						// apply immediately: packet options; "Keep GNSS powered" also switches the GNSS now
						if(evt->params.setting.data_len != sizeof(uint32_t)) {
							err_code = NRF_ERROR_INVALID_LENGTH;
						} else {
							uint32_t flags;
							memcpy(&flags, evt->params.setting.data, sizeof(flags));
							aprs_set_config_flags(flags);
							m_gnss_keep_active = (flags & APRS_FLAG_STARTUP_GNSS_KEEP) != 0;
							gnss_power_update();
							m_epaper_update_requested = true;
							err_code = NRF_SUCCESS;
						}
						break;

					case SETTINGS_ID_LORA_POWER:
						// apply immediately (from the next transmission)
						if(evt->params.setting.data_len != 1) {
							err_code = NRF_ERROR_INVALID_LENGTH;
						} else {
							err_code = lora_set_power(evt->params.setting.data[0]);
						}
						break;

					case SETTINGS_ID_WX_CALIB:
						// validate and apply immediately (no restart needed)
						err_code = wx_calib_set(evt->params.setting.data, evt->params.setting.data_len);
						break;

					case SETTINGS_ID_TIMEZONE:
						// validate and apply immediately, then redraw the clock
						if(evt->params.setting.data_len != WALL_CLOCK_TZ_SETTING_LEN) {
							err_code = NRF_ERROR_INVALID_LENGTH;
						} else if(!wall_clock_set_timezone_setting(evt->params.setting.data, evt->params.setting.data_len)) {
							err_code = NRF_ERROR_INVALID_DATA;
						} else {
							err_code = NRF_SUCCESS;
							m_epaper_update_requested = true;
						}
						break;

					case SETTINGS_ID_UNITS:
						if(evt->params.setting.data_len != 1 || evt->params.setting.data[0] > DISPLAY_UNITS_IMPERIAL) {
							err_code = NRF_ERROR_INVALID_DATA;
						} else {
							display_set_units(evt->params.setting.data[0]);
							m_epaper_update_requested = true;
							err_code = NRF_SUCCESS;
						}
						break;

					case SETTINGS_ID_CIRCLES:
						// validate and apply immediately, then redraw
						if(circles_set_setting(evt->params.setting.data, evt->params.setting.data_len)) {
							err_code = NRF_SUCCESS;
							m_epaper_update_requested = true;
						} else {
							err_code = NRF_ERROR_INVALID_DATA;
						}
						break;

					case SETTINGS_ID_DISPLAY_INVERT:
						// apply immediately, with a full refresh against ghosting
						if(evt->params.setting.data_len != 1 || evt->params.setting.data[0] > 1) {
							err_code = NRF_ERROR_INVALID_DATA;
						} else {
							display_set_inverted(evt->params.setting.data[0] != 0);
							m_epaper_force_full_refresh = true;
							m_epaper_update_requested = true;
							err_code = NRF_SUCCESS;
						}
						break;

					case SETTINGS_ID_BACKLIGHT:
						// validate and apply immediately
						if(evt->params.setting.data_len != 1 || evt->params.setting.data[0] > 2) {
							err_code = NRF_ERROR_INVALID_DATA;
						} else {
							m_backlight_mode = evt->params.setting.data[0];
							backlight_apply();
							err_code = NRF_SUCCESS;
						}
						break;

					case SETTINGS_ID_BEACONING:
						// validate and apply immediately
						if(tracker_set_beaconing(evt->params.setting.data, evt->params.setting.data_len)) {
							err_code = NRF_SUCCESS;
						} else {
							err_code = NRF_ERROR_INVALID_DATA;
						}
						break;

					case SETTINGS_ID_COMMENT_INTERVAL:
						// validate and apply immediately
						if(evt->params.setting.data_len != 1) {
							err_code = NRF_ERROR_INVALID_LENGTH;
						} else if(evt->params.setting.data[0] > APRS_COMMENT_EVERY_N_MAX) {
							err_code = NRF_ERROR_INVALID_DATA;
						} else {
							aprs_set_comment_interval(evt->params.setting.data[0]);
							err_code = NRF_SUCCESS;
						}
						break;

					case SETTINGS_ID_LORA_MOD_CONFIG:
						{
							uint8_t *requested_settings = evt->params.setting.data;

							err_code = lora_set_spreading_factor(requested_settings[0]);

							ret_code_t tmp_err_code = lora_set_bandwidth(requested_settings[1]);
							err_code = (tmp_err_code != NRF_SUCCESS) ? tmp_err_code : err_code;

							tmp_err_code = lora_set_coding_rate(requested_settings[2]);
							err_code = (tmp_err_code != NRF_SUCCESS) ? tmp_err_code : err_code;

							tmp_err_code = lora_set_ldro(requested_settings[3]);
							err_code = (tmp_err_code != NRF_SUCCESS) ? tmp_err_code : err_code;

							if(err_code != NRF_SUCCESS) {
								// at least one value could not be applied. Reload the stored value.

								uint8_t buf[4];
								size_t buf_len = sizeof(buf);

								if(settings_query(SETTINGS_ID_LORA_MOD_CONFIG, buf, &buf_len) == NRF_SUCCESS) {
									lora_set_spreading_factor(buf[0]);
									lora_set_bandwidth(buf[1]);
									lora_set_coding_rate(buf[2]);
									lora_set_ldro(buf[3]);
								}
							}
						}
						break;

					default:
						// other settings are not so critical that they have to be checked
						err_code = NRF_SUCCESS;
						break;
				}


				if(err_code == NRF_SUCCESS) {
					// if setting verified successfully, save it
					err_code = settings_write(
							evt->params.setting.setting_id,
							evt->params.setting.data,
							evt->params.setting.data_len);
				}

				if(err_code == NRF_SUCCESS) {
					aprs_service_notify_setting(
							&m_aprs_service, m_conn_handle,
							evt->params.setting.setting_id,
							true,
							evt->params.setting.data,
							evt->params.setting.data_len);
				} else {
					// setting could not be verified or written. Notify the currently stored value.
					notify_current_setting_value(evt->params.setting.setting_id, false);
				}
			}
			break;
	}
}


/**@brief Function for initializing services that will be used by the application.
*/
static void services_init(void)
{
	ret_code_t         err_code;
	nrf_ble_qwr_init_t qwr_init = {0};

	// Initialize Queued Write Module.
	qwr_init.error_handler = nrf_qwr_error_handler;

	err_code = nrf_ble_qwr_init(&m_qwr, &qwr_init);
	APP_ERROR_CHECK(err_code);

	// Initialize the Battery Service
	ble_bas_init_t bas_init;

	memset(&bas_init, 0, sizeof(bas_init));

	bas_init.evt_handler          = NULL;
	bas_init.support_notification = true;
	bas_init.p_report_ref         = NULL;
	bas_init.initial_batt_level   = 0;

	bas_init.bl_rd_sec            = SEC_OPEN;
	bas_init.bl_cccd_wr_sec       = SEC_OPEN;
	bas_init.bl_report_rd_sec     = SEC_OPEN;

	err_code = ble_bas_init(&m_ble_bas, &bas_init);
	APP_ERROR_CHECK(err_code);

	// Initialize the Location and Navigation Service
	err_code = lns_wrap_init();
	APP_ERROR_CHECK(err_code);

	// Initialize the APRS Service
	aprs_service_init_t aprs_init;

	memset(&aprs_init, 0, sizeof(aprs_init));

	aprs_init.callback = cb_aprs_service;

	err_code = aprs_service_init(&m_aprs_service, &aprs_init);
	APP_ERROR_CHECK(err_code);
}


/**@brief Function for handling the Connection Parameters Module.
 *
 * @details This function will be called for all events in the Connection Parameters Module which
 *          are passed to the application.
 *          @note All this function does is to disconnect. This could have been done by simply
 *                setting the disconnect_on_fail config parameter, but instead we use the event
 *                handler mechanism to demonstrate its use.
 *
 * @param[in] p_evt  Event received from the Connection Parameters Module.
 */
static void on_conn_params_evt(ble_conn_params_evt_t * p_evt)
{
	ret_code_t err_code;

	if (p_evt->evt_type == BLE_CONN_PARAMS_EVT_FAILED)
	{
		err_code = sd_ble_gap_disconnect(m_conn_handle, BLE_HCI_CONN_INTERVAL_UNACCEPTABLE);
		APP_ERROR_CHECK(err_code);
	}
}


/**@brief Function for handling a Connection Parameters error.
 *
 * @param[in] nrf_error  Error code containing information about what went wrong.
 */
static void conn_params_error_handler(uint32_t nrf_error)
{
	APP_ERROR_HANDLER(nrf_error);
}


/**@brief Function for initializing the Connection Parameters module.
*/
static void conn_params_init(void)
{
	ret_code_t             err_code;
	ble_conn_params_init_t cp_init;

	memset(&cp_init, 0, sizeof(cp_init));

	cp_init.p_conn_params                  = NULL;
	cp_init.first_conn_params_update_delay = FIRST_CONN_PARAMS_UPDATE_DELAY;
	cp_init.next_conn_params_update_delay  = NEXT_CONN_PARAMS_UPDATE_DELAY;
	cp_init.max_conn_params_update_count   = MAX_CONN_PARAMS_UPDATE_COUNT;
	cp_init.start_on_notify_cccd_handle    = BLE_GATT_HANDLE_INVALID;
	cp_init.disconnect_on_fail             = false;
	cp_init.evt_handler                    = on_conn_params_evt;
	cp_init.error_handler                  = conn_params_error_handler;

	err_code = ble_conn_params_init(&cp_init);
	APP_ERROR_CHECK(err_code);
}


/**@brief Function for starting timers.
*/
static void application_timers_start(void)
{
	ret_code_t err_code;

	err_code = app_timer_start(m_lowspeed_tick_timer, APP_TIMER_TICKS(15000), NULL);
	APP_ERROR_CHECK(err_code);

	err_code = app_timer_start(m_startup_timer, APP_TIMER_TICKS(6000), NULL);
	APP_ERROR_CHECK(err_code);

	err_code = app_timer_start(m_messages_timer, APP_TIMER_TICKS(1000), NULL);
	APP_ERROR_CHECK(err_code);
}


/**@brief Function for putting the chip into sleep mode.
 *
 * @note This function will not return.
 */
static void sleep_mode_enter(void)
{
	ret_code_t err_code;

	// switch off all LEDs
	led_off(LED_EPAPER_BACKLIGHT);
	led_off(LED_RED);
	led_off(LED_GREEN);
	led_off(LED_BLUE);

	// disable all buttons (including wakeup). Only Reset will wake the device.
	err_code = buttons_disable();
	APP_ERROR_CHECK(err_code);

	// switch off all external peripherals
	periph_pwr_stop_activity(PERIPH_PWR_FLAG_ALL);

	err_code = bsp_indication_set(BSP_INDICATE_IDLE);
	APP_ERROR_CHECK(err_code);

	// Prepare wakeup buttons.
	/*err_code = bsp_btn_ble_sleep_mode_prepare();
	APP_ERROR_CHECK(err_code);*/

	// Go to system-off mode (this function will not return; wakeup will cause a reset).
	err_code = sd_power_system_off();
	APP_ERROR_CHECK(err_code);
}


/**@brief Function for handling advertising events.
 *
 * @details This function will be called for advertising events which are passed to the application.
 *
 * @param[in] ble_adv_evt  Advertising event.
 */
static void on_adv_evt(ble_adv_evt_t ble_adv_evt)
{
	ret_code_t err_code;

	switch (ble_adv_evt)
	{
		case BLE_ADV_EVT_FAST:
			NRF_LOG_INFO("Fast advertising.");
			periph_pwr_start_activity(PERIPH_PWR_FLAG_LEDS);
			err_code = bsp_indication_set(BSP_INDICATE_ADVERTISING);
			APP_ERROR_CHECK(err_code);
			break;

		case BLE_ADV_EVT_SLOW:
			NRF_LOG_INFO("Slow advertising.");
			periph_pwr_stop_activity(PERIPH_PWR_FLAG_LEDS);
			err_code = bsp_indication_set(BSP_INDICATE_ADVERTISING_SLOW);
			APP_ERROR_CHECK(err_code);
			break;

		case BLE_ADV_EVT_IDLE:
			sleep_mode_enter();
			break;

		default:
			break;
	}
}


/**@brief Function for handling BLE events.
 *
 * @param[in]   p_ble_evt   Bluetooth stack event.
 * @param[in]   p_context   Unused.
 */
static void ble_evt_handler(ble_evt_t const * p_ble_evt, void * p_context)
{
	ret_code_t err_code = NRF_SUCCESS;

	switch (p_ble_evt->header.evt_id)
	{
		case BLE_GAP_EVT_DISCONNECTED:
			NRF_LOG_INFO("Disconnected.");
			// LED indication will be changed when advertising starts.

			periph_pwr_stop_activity(PERIPH_PWR_FLAG_CONNECTED);

			m_track_fast_conn = false;
			m_track_fast_refused = false;

			if(m_display_state == DISP_STATE_PASSKEY) {
				m_display_state = m_prev_display_state;
				m_epaper_update_requested = true;
			}
			break;

		case BLE_GAP_EVT_CONNECTED:
			NRF_LOG_INFO("Connected.");
			err_code = bsp_indication_set(BSP_INDICATE_CONNECTED);
			APP_ERROR_CHECK(err_code);
			m_conn_handle = p_ble_evt->evt.gap_evt.conn_handle;
			err_code = nrf_ble_qwr_conn_handle_assign(&m_qwr, m_conn_handle);
			APP_ERROR_CHECK(err_code);

			// enable external peripherals
			periph_pwr_start_activity(PERIPH_PWR_FLAG_LEDS);
			periph_pwr_start_activity(PERIPH_PWR_FLAG_CONNECTED);

			m_track_fast_conn = false;
			m_track_fast_refused = false;
			break;

		case BLE_GAP_EVT_CONN_PARAM_UPDATE:
			// a track download asked for a short interval, but the phone chose a long one:
			// back to the normal parameters right away (ble_conn_params would otherwise
			// keep asking and finally disconnect)
			if(m_track_fast_conn && p_ble_evt->evt.gap_evt.params.conn_param_update.conn_params.max_conn_interval
					> MSEC_TO_UNITS(30, UNIT_1_25_MS)) {
				m_track_fast_refused = true;
				if(ble_conn_params_change_conn_params(m_conn_handle, NULL) == NRF_SUCCESS) {
					m_track_fast_conn = false;
				}
			}
			break;

		case BLE_GAP_EVT_PHY_UPDATE_REQUEST:
			{
				NRF_LOG_DEBUG("PHY update request.");
				ble_gap_phys_t const phys =
				{
					.rx_phys = BLE_GAP_PHY_AUTO,
					.tx_phys = BLE_GAP_PHY_AUTO,
				};
				err_code = sd_ble_gap_phy_update(p_ble_evt->evt.gap_evt.conn_handle, &phys);
				APP_ERROR_CHECK(err_code);
			} break;

		case BLE_GATTC_EVT_TIMEOUT:
			// Disconnect on GATT Client timeout event.
			NRF_LOG_DEBUG("GATT Client Timeout.");
			err_code = sd_ble_gap_disconnect(p_ble_evt->evt.gattc_evt.conn_handle,
					BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
			APP_ERROR_CHECK(err_code);
			break;

		case BLE_GATTS_EVT_TIMEOUT:
			// Disconnect on GATT Server timeout event.
			NRF_LOG_DEBUG("GATT Server Timeout.");
			err_code = sd_ble_gap_disconnect(p_ble_evt->evt.gatts_evt.conn_handle,
					BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
			APP_ERROR_CHECK(err_code);
			break;

		case BLE_GAP_EVT_PASSKEY_DISPLAY:
			memcpy(m_passkey, p_ble_evt->evt.gap_evt.params.passkey_display.passkey, sizeof(m_passkey));

			m_prev_display_state = m_display_state;
			m_display_state = DISP_STATE_PASSKEY;
			m_epaper_update_requested = true;
			break;

		default:
			// No implementation needed.
			break;
	}
}


/**@brief Callback function for the voltage monitor. */
static void cb_voltage_monitor(int16_t *meas_millivolt, uint8_t bat_percent)
{
	ret_code_t err_code;

	m_bat_percent = bat_percent;
	m_bat_millivolt = meas_millivolt[0];

	m_epaper_update_requested = true;

	NRF_LOG_INFO("VBAT measured: %d mV (-> %d %%)", meas_millivolt[0], bat_percent);

	err_code = ble_bas_battery_level_update(&m_ble_bas, bat_percent, BLE_CONN_HANDLE_ALL);

	switch(err_code)
	{
		case NRF_ERROR_INVALID_STATE:
		case NRF_ERROR_RESOURCES:
		case NRF_ERROR_BUSY:
		case BLE_ERROR_GATTS_SYS_ATTR_MISSING:
			/* these may happen during normal operation */
			break;

		default:
			APP_ERROR_CHECK(err_code);
			break;
	}
}

/* The GNSS is powered while the tracker runs, "Keep GNSS powered" is on or a
 * track is recorded. */
static bool gnss_needed(void)
{
	return m_gnss_keep_active || m_tracker_active || tracklog_is_recording();
}

static bool m_gnss_needed_applied = false; // gnss_needed() when the power was switched last

/* Switch the GNSS on or off after one of the conditions above changed (from the
 * main loop, Bluetooth and the buttons). */
static void gnss_power_update(void)
{
	CRITICAL_REGION_ENTER();

	bool needed = gnss_needed();
	if(needed != m_gnss_needed_applied) {
		m_gnss_needed_applied = needed;

		// the GNSS is the main heat source inside the case (sensor correction model)
		wx_calib_set_heating(needed, time_base_get());

		if(needed) {
			APP_ERROR_CHECK(gps_power_on());

			// as the GPS is a major power drain, we increase the voltage monitor's
			// update rate while it is on.
			voltage_monitor_stop();
			voltage_monitor_start(VOLTAGE_MONITOR_INTERVAL_ACTIVE);
		} else {
			APP_ERROR_CHECK(gps_power_off());

			// GPS is off -> go to lower rate again
			voltage_monitor_stop();
			voltage_monitor_start(VOLTAGE_MONITOR_INTERVAL_IDLE);
		}
	}

	CRITICAL_REGION_EXIT();
}


/**@brief Callback function for the GPS. */
static void cb_gps(gps_evt_t evt, const nmea_data_t *data)
{
	switch(evt) {
		case GPS_EVT_RESET_COMPLETE:
			// tracker may have been activated by autostart, so we should not turn
			// off in that case. The same applies to a restored "Keep GNSS powered"
			// and a track recording that continues after a reset.
			if(!gnss_needed()) {
				APP_ERROR_CHECK(gps_power_off());
			}
			break;

		case GPS_EVT_DATA_RECEIVED:
			// make a copy for display rendering
			m_nmea_data = *data;
			m_nmea_has_position = m_nmea_has_position || m_nmea_data.pos_valid;

			//APP_ERROR_CHECK(lns_wrap_update_data(data));

			if(data->datetime_valid) {
				wall_clock_set_from_gnss(&data->datetime);
				if(wall_clock_is_valid()) {
					messages_fix_times((uint32_t)wall_clock_get_unix(), (uint32_t)(time_base_get() / 1000));
				}
			}

			// track log: it decides itself whether this readout becomes a point
			{
				tracklog_fix_t fix = {
					.valid = data->pos_valid,
					.time  = wall_clock_is_valid() ? (uint32_t)wall_clock_get_unix() : 0,
					.lat   = data->lat,
					.lon   = data->lon,
					.alt   = data->altitude,
				};

				CRITICAL_REGION_ENTER();
				tracklog_fix(&fix);
				CRITICAL_REGION_EXIT();
			}

			circles_redraw_check();

			if(m_tracker_active) {
				aprs_args_t aprs_args;
				aprs_args.vbat_millivolt = m_bat_millivolt;

				aprs_args.transmit_env_data = m_bme280_updated;
				if(m_bme280_updated) {
					// values corrected with the calibration table (if active)
					wx_calib_apply(bme280_get_temperature(), bme280_get_humidity(), bme280_get_pressure(),
							&aprs_args.temperature_celsius,
							&aprs_args.humidity_rH,
							&aprs_args.pressure_hPa);
				}

				tracker_run(data, &aprs_args);
			}
			break;
	}
}


static void cb_lora(lora_evt_t evt, const lora_evt_data_t *data)
{
	ret_code_t err_code;

	bool     decode_ok;
	uint64_t rx_timestamp;
	bool     rx_time_valid;

	aprs_frame_t decoded_frame;
	aprs_rx_raw_data_t raw;

	// only the user changes the screens: a received packet just shows up on the RX overview
	// if that is on the display already (new messages still open the messages screen)
	bool switch_to_rxd = (m_display_state == DISP_STATE_LORA_RX_OVERVIEW);

	switch(evt)
	{
		case LORA_EVT_PACKET_RECEIVED:
			// try to parse the packet.
			rx_timestamp = wall_clock_get_unix();
			rx_time_valid = wall_clock_is_valid();

			decode_ok = aprs_parse_frame(
			                       data->rx_packet_data.data,
			                       data->rx_packet_data.data_len,
			                       &decoded_frame);

			// APRS messages for us and acks of our messages
			if(messages_on_rx(data->rx_packet_data.data, data->rx_packet_data.data_len, time_base_get())
					&& m_display_state != DISP_STATE_PASSKEY) {
				// show a new message right away, also from the menu
				menusystem_close();
				m_display_state = DISP_STATE_MESSAGES;
				m_display_msg_page = 0;
				m_epaper_update_requested = true;
				switch_to_rxd = false;
			}

			if(decode_ok) {
				// every frame counts for the list of heard stations (position only from position reports)
				char own_call[16];
				aprs_get_source(own_call, sizeof(own_call));
				if(strcasecmp(decoded_frame.source, own_call) != 0) {
					stations_rx_t heard = {
						.call      = decoded_frame.source,
						.has_pos   = decoded_frame.has_pos,
						.lat       = decoded_frame.lat,
						.lon       = decoded_frame.lon,
						.alt       = decoded_frame.alt,
						.unix_time = rx_time_valid ? (uint32_t)rx_timestamp : 0,
						.rssi      = data->rx_packet_data.rssi,
						.snr       = data->rx_packet_data.snr,
						.table     = decoded_frame.table,
						.symbol    = decoded_frame.symbol,
						.via       = decoded_frame.via,
						.comment   = decoded_frame.comment,
					};
					stations_heard(&heard, time_base_get());
				}
			}

			if(decode_ok) {
				raw.rssi       = data->rx_packet_data.rssi;
				raw.signalRssi = data->rx_packet_data.signalRssi;
				raw.snr        = data->rx_packet_data.snr;

				memcpy(raw.data, data->rx_packet_data.data, data->rx_packet_data.data_len);
				raw.data_len = data->rx_packet_data.data_len;

				uint8_t idx = aprs_rx_history_insert(
						&decoded_frame,
						&raw,
						rx_timestamp,
						rx_time_valid,
						m_display_rx_index);

				if(switch_to_rxd) {
					m_display_rx_index = idx;
				}
			} else {
				m_last_undecodable_data.rssi       = data->rx_packet_data.rssi;
				m_last_undecodable_data.signalRssi = data->rx_packet_data.signalRssi;
				m_last_undecodable_data.snr        = data->rx_packet_data.snr;

				memcpy(m_last_undecodable_data.data, data->rx_packet_data.data, data->rx_packet_data.data_len);
				m_last_undecodable_data.data_len = data->rx_packet_data.data_len;

				m_last_undecodable_timestamp = rx_timestamp;

				if(switch_to_rxd) {
					m_display_rx_index = APRS_RX_HISTORY_SIZE;
				}
			}

			if(switch_to_rxd) {
				m_display_state = DISP_STATE_LORA_RX_OVERVIEW;
			}

			err_code = aprs_service_notify_rx_message(
					&m_aprs_service,
					m_conn_handle,
					data->rx_packet_data.data,
					data->rx_packet_data.data_len);

			switch(err_code) {
				case NRF_ERROR_RESOURCES:
				case NRF_ERROR_INVALID_STATE:
				case NRF_ERROR_BUSY:
				case NRF_ERROR_FORBIDDEN:
				case BLE_ERROR_GATTS_SYS_ATTR_MISSING:
					// these may happen in normal operation -> do nothing
					break;

				default:
					// check all other error codes
					APP_ERROR_CHECK(err_code);
					break;
			}

			m_lora_rx_busy = false;
			m_epaper_update_requested = true;
			break;

		case LORA_EVT_CONFIGURED_IDLE:
			if(m_shutdown_flags & SHUTDOWN_FLAG_INITIATED) {
				lora_power_off();
			} else if(m_lora_rx_active) {
				lora_start_rx();
			} else {
				lora_power_off();
			}
			break;

		case LORA_EVT_RX_STARTED:
			m_lora_rx_busy = true;
			m_epaper_update_requested = true;
			break;

		case LORA_EVT_TX_STARTED:
			m_lora_tx_busy = true;
			m_epaper_update_requested = true;
			break;

		case LORA_EVT_TX_COMPLETE:
			m_lora_tx_busy = false;
			m_epaper_update_requested = true;
			break;

		case LORA_EVT_OFF:
			m_lora_rx_busy = false;
			m_lora_tx_busy = false;
			m_epaper_update_requested = true;
			m_shutdown_flags |= SHUTDOWN_FLAG_LORA_OFF;
			break;

		default:
			break;
	}
}


/**@brief Tracker event handler.
 */
static void cb_tracker(tracker_evt_t evt)
{
	switch(evt) {
		case TRACKER_EVT_TRANSMISSION_STARTED:
			m_bme280_updated = false;
			m_epaper_update_requested = true;
			break;
	}
}


/**@brief BME280 event handler.
 */
static void cb_bme280(bme280_evt_t evt)
{
	switch(evt) {
		case BME280_EVT_INIT_DONE:
			NRF_LOG_INFO("BME280 detected.");
			break;

		case BME280_EVT_INIT_NOT_PRESENT:
			NRF_LOG_WARNING("BME280 is not present.");
			break;

		case BME280_EVT_COMMUNICATION_ERROR:
			NRF_LOG_ERROR("BME280 communication error.");
			break;

		case BME280_EVT_READOUT_COMPLETE:
			m_bme280_updated = true;
			m_bme280_has_readout = true;
			m_bme280_last_readout_time = time_base_get();
			NRF_LOG_INFO("BME280 readout complete.");
			break;
	}
}


/**@brief Buttons callback.
 */
static void cb_buttons(uint8_t btn_id, uint8_t evt)
{
	// light: auto = on for 3 s after any button event; always on / off: nothing to do
	if(m_backlight_mode == 0) {
		APP_ERROR_CHECK(app_timer_stop(m_backlight_timer));
		led_on(LED_EPAPER_BACKLIGHT);
		APP_ERROR_CHECK(app_timer_start(m_backlight_timer, APP_TIMER_TICKS(3000), NULL));
	}

	// a long message text starts from the beginning again (scrolls after 2 s without a button)
	msg_scroll_reset();

	// ensure the BME280 readout is up to date if the user is interacting with the device
	readout_bme280_if_already_powered();

	switch(btn_id)
	{
		case BUTTONS_BTN_TOUCH:
			if(evt == APP_BUTTON_PUSH) {
				// The transmitter interferes with the touch button, so we
				// ignore "critical" inputs while a packet is transmitted.
				if(!m_lora_tx_busy) {
					if(menusystem_is_active()) {
						menusystem_input(MENUSYSTEM_INPUT_NEXT);
					} else if(m_display_state == DISP_STATE_LORA_RX_OVERVIEW) {
						const aprs_rx_history_t *history = aprs_get_rx_history();

						// skip unset entries
						do {
							m_display_rx_index++;
						} while(m_display_rx_index < APRS_RX_HISTORY_SIZE
								&& history->history[m_display_rx_index].rx_timestamp == 0);

						m_display_rx_index %= (APRS_RX_HISTORY_SIZE + 1);
					} else if(m_display_state == DISP_STATE_CIRCLES) {
						// zoom in by 20 % per touch up to 200 %, then back to 100 %
						display_circles_zoom_step();
					} else if(m_display_state == DISP_STATE_MESSAGES) {
						// next page of older messages, wraps to the newest
						uint8_t pages = (messages_count() + 3) / 4;
						m_display_msg_page = (pages > 0) ? (uint8_t)((m_display_msg_page + 1) % pages) : 0;
					}

					// always refresh the display when touch button is pressed
					// (only uses minimal additional power because the
					// backlight is on anyways and the display therefore
					// already powered).
					m_epaper_update_requested = true;
				}
			}
			break;

		case BUTTONS_BTN_1:
			if(evt == APP_BUTTON_PUSH) {
				if(menusystem_is_active()) {
					menusystem_input(MENUSYSTEM_INPUT_CONFIRM);
				} else if(m_display_state == DISP_STATE_PASSKEY) {
					m_display_state = m_prev_display_state;
					m_epaper_update_requested = true;
				} else if(buttons_button_is_pressed(BUTTONS_BTN_TOUCH)) {
					// cycle through various module enable states:
					// all off -> RX on -> RX+TX on -> TX on -> all off.
					// Transitions are processed by the menusystem callback function to
					// avoid code duplication.
					if(!m_lora_rx_active && !m_tracker_active) {
						cb_menusystem(MENUSYSTEM_EVT_RX_ENABLE, NULL);
					} else if(m_lora_rx_active && !m_tracker_active) {
						cb_menusystem(MENUSYSTEM_EVT_TRACKER_ENABLE, NULL);
					} else if(m_lora_rx_active && m_tracker_active) {
						cb_menusystem(MENUSYSTEM_EVT_RX_DISABLE, NULL);
					} else {
						cb_menusystem(MENUSYSTEM_EVT_TRACKER_DISABLE, NULL);
					}
				} else {
					// cycle through the displays
					if(m_display_state == DISP_CYCLE_LAST) {
						m_display_state = DISP_CYCLE_FIRST;
					} else {
						m_display_state++;
					}

					m_epaper_update_requested = true;
				}
			} else if(evt == BUTTONS_EVT_LONGPRESS) {
				if(!menusystem_is_active()) {
					menusystem_enter();
					m_epaper_update_requested = true;
				}
			}
			break;
	}
}


/**@brief Settings callback.
 */
static void cb_settings(settings_evt_t evt, settings_id_t id)
{
	uint8_t buffer[64];
	size_t  len;

	ret_code_t err_code;

	switch(evt) {
		case SETTINGS_EVT_INIT:
			NRF_LOG_INFO("Settings initialized. Loading...");

			// read all settings and forward them to the relevant modules
			len = sizeof(buffer);
			err_code = settings_query(SETTINGS_ID_SOURCE_CALL, buffer, &len);
			if(err_code == NRF_SUCCESS) {
				NRF_LOG_INFO("Source call loaded: %s", NRF_LOG_PUSH((char*)buffer));
				aprs_service_set_mycall(&m_aprs_service, (const char *)buffer);
				aprs_set_source((const char *)buffer);
			} else {
				NRF_LOG_WARNING("Error while loading source call: 0x%08x", err_code);
				aprs_set_source(APRS_SOURCE);
			}

			len = sizeof(buffer);
			err_code = settings_query(SETTINGS_ID_SYMBOL_CODE, buffer, &len);
			if(err_code == NRF_SUCCESS) {
				NRF_LOG_INFO("Symbol code loaded: %c%c", buffer[0], buffer[1]);
				aprs_service_set_symbol(&m_aprs_service, buffer[0], buffer[1]);
				aprs_set_icon(buffer[0], buffer[1]);
			} else {
				NRF_LOG_WARNING("Error while loading symbol code: 0x%08x", err_code);
				aprs_set_icon(APRS_SYMBOL_TABLE, APRS_SYMBOL_ICON);
			}

			len = sizeof(buffer);
			err_code = settings_query(SETTINGS_ID_COMMENT, buffer, &len);
			if(err_code == NRF_SUCCESS) {
				NRF_LOG_INFO("Comment loaded: %s", NRF_LOG_PUSH((char*)buffer));
				aprs_service_set_comment(&m_aprs_service, (const char *)buffer);
				aprs_set_comment((const char *)buffer);
			} else {
				NRF_LOG_WARNING("Error while loading comment: 0x%08x", err_code);
				aprs_set_comment(APRS_COMMENT);
			}

			len = sizeof(buffer);
			err_code = settings_query(SETTINGS_ID_LORA_POWER, buffer, &len);
			if(err_code == NRF_SUCCESS) {
				NRF_LOG_INFO("LoRa power loaded: %i", buffer[0]);
				lora_set_power(buffer[0]);
			} else {
				NRF_LOG_WARNING("Error while loading LoRa power: 0x%08x", err_code);
				// use default power set in lora_init().
			}

			len = sizeof(buffer);
			err_code = settings_query(SETTINGS_ID_APRS_FLAGS, buffer, &len);
			if(err_code == NRF_SUCCESS) {
				uint32_t flags = *(uint32_t*)buffer;
				NRF_LOG_INFO("APRS flags loaded: 0x%08x", flags);
				aprs_set_config_flags(flags);
			} else {
				NRF_LOG_WARNING("Error while loading APRS flags: 0x%08x", err_code);
				// use default flags set in aprs_init().
			}

			len = sizeof(buffer);
			err_code = settings_query(SETTINGS_ID_RF_FREQUENCY, buffer, &len);
			if(err_code == NRF_SUCCESS) {
				uint32_t rf_freq_hz = *(uint32_t*)buffer;
				NRF_LOG_INFO("LoRa RF frequency loaded: %d Hz", rf_freq_hz);
				lora_set_rf_freq(rf_freq_hz);
			} else {
				NRF_LOG_WARNING("Error while loading LoRa RF frequency: 0x%08x", err_code);
				// use default frequency set in aprs_init().
			}

			len = sizeof(buffer);
			err_code = settings_query(SETTINGS_ID_LORA_MOD_CONFIG, buffer, &len);
			if(err_code == NRF_SUCCESS) {
				NRF_LOG_INFO("LoRa Modulation Config loaded: 0x%02x 0x%02x 0x%02x 0x%02x", buffer[0], buffer[1], buffer[2], buffer[3]);
				lora_set_spreading_factor(buffer[0]);
				lora_set_bandwidth(buffer[1]);
				lora_set_coding_rate(buffer[2]);
				lora_set_ldro(buffer[3]);
			} else {
				NRF_LOG_WARNING("Error while loading LoRa Modulation Config: 0x%08x", err_code);

				// Coming from the "Poland" build of v1.1 (commit 5605f41): it had
				// SF9 / 125 kHz / CR 4/7 / LDRO off fixed in the code and no
				// modulation setting. With the Polish frequency stored, keep using
				// these parameters and store them, instead of the SF12 default.
				// (the SX1262 register value gives 434854999 Hz back, so compare with a tolerance)
				uint32_t rf_freq = lora_get_rf_freq();
				if(rf_freq >= 434854000 && rf_freq <= 434856000) {
					static const uint8_t pl_mod[4] = {9, 0x04, 3, 0};

					lora_set_spreading_factor(pl_mod[0]);
					lora_set_bandwidth(pl_mod[1]);
					lora_set_coding_rate(pl_mod[2]);
					lora_set_ldro(pl_mod[3]);

					m_store_pl_mod = true; // stored from the main loop (one flash write at a time)
					NRF_LOG_INFO("Polish modulation restored");
				}
			}

			{
				// the calibration table is larger than the shared buffer
				uint8_t calib_buf[WX_CALIB_MAX_LEN];
				size_t calib_len = sizeof(calib_buf);

				err_code = settings_query(SETTINGS_ID_WX_CALIB, calib_buf, &calib_len);
				if(err_code == NRF_SUCCESS) {
					err_code = wx_calib_set(calib_buf, calib_len);
					NRF_LOG_INFO("BME280 calibration loaded: 0x%08x, active: %d", err_code, wx_calib_is_active());
				} else {
					NRF_LOG_INFO("No BME280 calibration stored: 0x%08x", err_code);

#ifdef HAVE_OWNER_CALIB
					if(NRF_FICR->DEVICEADDR[0] == OWNER_DEVICEADDR0) {
						err_code = wx_calib_set(OWNER_CALIB, sizeof(OWNER_CALIB));
						m_store_owner_calib = (err_code == NRF_SUCCESS);
						NRF_LOG_INFO("Built-in calibration of this T-Echo applied: 0x%08x", err_code);
					}
#endif
				}
			}

			len = sizeof(buffer);
			err_code = settings_query(SETTINGS_ID_TIMEZONE, buffer, &len);
			if(err_code == NRF_SUCCESS) {
				bool tz_ok = wall_clock_set_timezone_setting(buffer, len);
				NRF_LOG_INFO("Time zone loaded: valid=%d", tz_ok);
			} else {
				NRF_LOG_INFO("No time zone stored, using UTC: 0x%08x", err_code);
			}

			len = sizeof(buffer);
			err_code = settings_query(SETTINGS_ID_UNITS, buffer, &len);
			if(err_code == NRF_SUCCESS && len >= 1) {
				display_set_units(buffer[0]);
			}

			len = sizeof(buffer);
			err_code = settings_query(SETTINGS_ID_DISPLAY_INVERT, buffer, &len);
			if(err_code == NRF_SUCCESS && len >= 1) {
				display_set_inverted(buffer[0] != 0);
			}

			len = sizeof(buffer);
			err_code = settings_query(SETTINGS_ID_BACKLIGHT, buffer, &len);
			if(err_code == NRF_SUCCESS && len >= 1 && buffer[0] <= 2 && buffer[0] != m_backlight_mode) {
				m_backlight_mode = buffer[0];
				backlight_apply();
			}

			{
				// messages saved by earlier firmware (before the flash log)
				size_t msg_len = sizeof(m_msg_saved);
				if(settings_query(SETTINGS_ID_MESSAGES, m_msg_saved, &msg_len) == NRF_SUCCESS) {
					m_msg_saved_len = msg_len;
					m_msg_restore_pending = true;
					messages_restore_saved();
				}
			}

			len = sizeof(buffer);
			err_code = settings_query(SETTINGS_ID_CIRCLES, buffer, &len);
			if(err_code == NRF_SUCCESS) {
				bool circles_ok = circles_set_setting(buffer, len);
				NRF_LOG_INFO("Circles loaded: valid=%d", circles_ok);
			}

			len = sizeof(buffer);
			err_code = settings_query(SETTINGS_ID_BEACONING, buffer, &len);
			if(err_code == NRF_SUCCESS) {
				bool beaconing_ok = tracker_set_beaconing(buffer, len);
				NRF_LOG_INFO("Beaconing loaded: valid=%d", beaconing_ok);
			}

			len = sizeof(buffer);
			err_code = settings_query(SETTINGS_ID_COMMENT_INTERVAL, buffer, &len);
			if(err_code == NRF_SUCCESS && len >= 1 && buffer[0] <= APRS_COMMENT_EVERY_N_MAX) {
				NRF_LOG_INFO("Comment interval loaded: %d", buffer[0]);
				aprs_set_comment_interval(buffer[0]);
			} else {
				NRF_LOG_INFO("No comment interval stored, using automatic: 0x%08x", err_code);
			}
			break;

		case SETTINGS_EVT_UPDATE_COMPLETE:
			// whenever the last BLE symbol code was stored, also update the
			// current APRS symbol
			if(id == SETTINGS_ID_LAST_BLE_SYMBOL) {
				aprs_get_icon((char*)&buffer[0], (char*)&buffer[1]);
				settings_write(SETTINGS_ID_SYMBOL_CODE, buffer, 2);
			}
			break;
	}
}


/**@brief Set or clear a state flag in the APRS flags and store them, so the
 * state is restored after shutdown and reset (see apply_startup_settings()).
 */
static void persist_state_flag(uint32_t flag, bool set)
{
	uint32_t flags = aprs_get_config_flags();
	uint32_t new_flags = set ? (flags | flag) : (flags & ~flag);

	if(new_flags != flags) {
		aprs_set_config_flags(new_flags);

		ret_code_t err_code = settings_write(SETTINGS_ID_APRS_FLAGS, (uint8_t*)&new_flags, sizeof(new_flags));
		if(err_code != NRF_SUCCESS) {
			NRF_LOG_WARNING("Could not store the APRS flags: 0x%08x", err_code);
		}
	}
}


static void persist_gnss_keep_active(bool keep)
{
	persist_state_flag(APRS_FLAG_STARTUP_GNSS_KEEP, keep);
}


/**@brief Bluetooth on or off. Off: the connection is closed and the T-Echo does
 * not advertise any more (it cannot be found and saves some energy).
 */
static void ble_set_enabled(bool on)
{
	m_ble_enabled = on;

	// no automatic advertising after a disconnect while Bluetooth is off
	m_advertising.adv_modes_config.ble_adv_on_disconnect_disabled = !on;

	if(on) {
		if(m_conn_handle == BLE_CONN_HANDLE_INVALID) {
			ret_code_t err_code = ble_advertising_start(&m_advertising, BLE_ADV_MODE_FAST);
			if(err_code != NRF_SUCCESS && err_code != NRF_ERROR_INVALID_STATE) {
				NRF_LOG_WARNING("advertising not started: 0x%08x", err_code);
			}
		}
	} else {
		if(m_conn_handle != BLE_CONN_HANDLE_INVALID) {
			(void)sd_ble_gap_disconnect(m_conn_handle, BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
		}
		(void)sd_ble_gap_adv_stop(m_advertising.adv_handle);
		periph_pwr_stop_activity(PERIPH_PWR_FLAG_LEDS);
		(void)bsp_indication_set(BSP_INDICATE_IDLE);
	}
}


/**@brief Menusystem callback.
 */
static void cb_menusystem(menusystem_evt_t evt, const menusystem_evt_data_t *data)
{
	bool gnss_cold_reboot_request = false;

	switch(evt) {
		case MENUSYSTEM_EVT_EXIT_MENU:
			break;

		case MENUSYSTEM_EVT_RX_ENABLE:
			m_msg_rx_hold = false; // the user decides about the receiver now
			m_lora_rx_active = true;
			lora_start_rx();
			break;

		case MENUSYSTEM_EVT_RX_DISABLE:
			m_msg_rx_hold = false;
			m_lora_rx_active = false;
			lora_power_off();
			break;

		case MENUSYSTEM_EVT_TRACKER_ENABLE:
			if(aprs_can_build_frame()) {
				m_tracker_active = true;
				tracker_reset_tx_counter();
				tracker_force_tx();
			}
			break;

		case MENUSYSTEM_EVT_TRACKER_DISABLE:
			m_tracker_active = false;
			break;

		case MENUSYSTEM_EVT_GNSS_WARMUP_ENABLE:
			m_gnss_keep_active = true;
			persist_gnss_keep_active(true);
			break;

		case MENUSYSTEM_EVT_GNSS_WARMUP_DISABLE:
			m_gnss_keep_active = false;
			persist_gnss_keep_active(false);
			break;

		case MENUSYSTEM_EVT_GNSS_COLD_REBOOT:
			m_gnss_keep_active = true; // power is required for cold restart
			persist_gnss_keep_active(true); // the menu shows "on" now, keep it that way
			gnss_cold_reboot_request = true;
			break;

		case MENUSYSTEM_EVT_TRACK_START:
			(void)track_command(TRACK_CMD_START, 0);
			break;

		case MENUSYSTEM_EVT_TRACK_STOP:
			(void)track_command(TRACK_CMD_STOP, 0);
			break;

		case MENUSYSTEM_EVT_TRACK_DELETE:
			(void)track_command(TRACK_CMD_DELETE, 0);
			break;

		case MENUSYSTEM_EVT_TRACK_DELETE_ONE:
			(void)track_command(TRACK_CMD_DELETE_ONE, data->track.id);
			break;

		case MENUSYSTEM_EVT_TIMEZONE_CHANGED:
			if(wall_clock_set_timezone(data->time_zone.offset_min, data->time_zone.dst_rule)) {
				uint8_t buf[WALL_CLOCK_TZ_SETTING_LEN];
				wall_clock_encode_timezone_setting(data->time_zone.offset_min, data->time_zone.dst_rule, buf);

				ret_code_t err_code = settings_write(SETTINGS_ID_TIMEZONE, buf, sizeof(buf));
				if(err_code != NRF_SUCCESS) {
					NRF_LOG_WARNING("Could not store time zone: 0x%08x", err_code);
				}
			}
			break;

		case MENUSYSTEM_EVT_BLE_ENABLE:
			ble_set_enabled(true);
			persist_state_flag(APRS_FLAG_STARTUP_BLE_OFF, false);
			break;

		case MENUSYSTEM_EVT_BLE_DISABLE:
			ble_set_enabled(false);
			persist_state_flag(APRS_FLAG_STARTUP_BLE_OFF, true);
			break;

		case MENUSYSTEM_EVT_INVERT_ENABLE:
		case MENUSYSTEM_EVT_INVERT_DISABLE:
			{
				uint8_t inverted = (evt == MENUSYSTEM_EVT_INVERT_ENABLE) ? 1 : 0;
				display_set_inverted(inverted != 0);
				m_epaper_force_full_refresh = true;
				m_epaper_update_requested = true;

				ret_code_t err_code = settings_write(SETTINGS_ID_DISPLAY_INVERT, &inverted, sizeof(inverted));
				if(err_code != NRF_SUCCESS) {
					NRF_LOG_WARNING("Could not store the inverted colors: 0x%08x", err_code);
				}
			}
			break;

		case MENUSYSTEM_EVT_BACKLIGHT_CHANGED:
			if(data->backlight.mode <= 2) {
				uint8_t mode = data->backlight.mode;
				m_backlight_mode = mode;
				backlight_apply();

				ret_code_t err_code = settings_write(SETTINGS_ID_BACKLIGHT, &mode, sizeof(mode));
				if(err_code != NRF_SUCCESS) {
					NRF_LOG_WARNING("Could not store the light mode: 0x%08x", err_code);
				}
			}
			break;

		case MENUSYSTEM_EVT_UNITS_CHANGED:
			if(data->units.units <= DISPLAY_UNITS_IMPERIAL) {
				uint8_t units = data->units.units;
				display_set_units(units);

				ret_code_t err_code = settings_write(SETTINGS_ID_UNITS, &units, sizeof(units));
				if(err_code != NRF_SUCCESS) {
					NRF_LOG_WARNING("Could not store units: 0x%08x", err_code);
				}
			}
			break;

		case MENUSYSTEM_EVT_COMMENT_INTERVAL_CHANGED:
			if(data->comment_interval.every_n <= APRS_COMMENT_EVERY_N_MAX) {
				uint8_t every_n = data->comment_interval.every_n;
				aprs_set_comment_interval(every_n);

				ret_code_t err_code = settings_write(SETTINGS_ID_COMMENT_INTERVAL, &every_n, sizeof(every_n));
				if(err_code != NRF_SUCCESS) {
					NRF_LOG_WARNING("Could not store comment interval: 0x%08x", err_code);
				}
			}
			break;

		case MENUSYSTEM_EVT_APRS_SYMBOL_CHANGED:
			{
				char table = data->aprs_symbol.table;
				char symbol = data->aprs_symbol.symbol;

				APP_ERROR_CHECK(aprs_service_set_symbol(&m_aprs_service, table, symbol));

				uint8_t buf[2] = {table, symbol};
				settings_write(SETTINGS_ID_SYMBOL_CODE, buf, sizeof(buf));

				aprs_set_icon(table, symbol);
				beaconing_follow_symbol(table, symbol);
			}
			break;

		case MENUSYSTEM_EVT_LORA_POWER_CHANGED:
			if(data->lora_power.power != lora_get_power()) {
				APP_ERROR_CHECK(lora_set_power(data->lora_power.power));

				uint8_t buf = data->lora_power.power;
				settings_write(SETTINGS_ID_LORA_POWER, &buf, sizeof(buf));
			}
			break;

		case MENUSYSTEM_EVT_APRS_FLAGS_CHANGED:
			settings_write(SETTINGS_ID_APRS_FLAGS, (uint8_t*)&data->aprs_flags.flags, sizeof(data->aprs_flags.flags));
			break;

		case MENUSYSTEM_EVT_SHUTDOWN:
			// initiate the shutdown (the message log is completed meanwhile, see process_messages())
			m_shutdown_flags = SHUTDOWN_FLAG_INITIATED;
			m_shutdown_start = time_base_get();

			// clear the display
			m_display_state = DISP_STATE_CLEAR;
			m_epaper_update_requested = true;
			m_epaper_force_full_refresh = true;

			// switching off ends a track recording (a reset does not)
			(void)track_command(TRACK_CMD_STOP, 0);

			// put LoRa into low power mode
			m_lora_rx_active = false;
			m_tracker_active = false;
			if(lora_is_off()) {
				m_shutdown_flags |= SHUTDOWN_FLAG_LORA_OFF;
			} else {
				lora_power_off();
			}
			break;

		case MENUSYSTEM_EVT_REDRAW_REQUIRED:
			// redraw is requested for all menu events, see below
			break;
	}

	gnss_power_update();

	if(gnss_cold_reboot_request) {
		APP_ERROR_CHECK(gps_cold_restart());
	}

	m_epaper_update_requested = true;
}

/**@brief Function for initializing the BLE stack.
 *
 * @details Initializes the SoftDevice and the BLE event interrupt.
 */
static void ble_stack_init(void)
{
	ret_code_t err_code;

	err_code = nrf_sdh_enable_request();
	APP_ERROR_CHECK(err_code);

	// Configure the BLE stack using the default settings.
	// Fetch the start address of the application RAM.
	uint32_t ram_start = 0;
	err_code = nrf_sdh_ble_default_cfg_set(APP_BLE_CONN_CFG_TAG, &ram_start);
	APP_ERROR_CHECK(err_code);

	// Enable BLE stack.
	err_code = nrf_sdh_ble_enable(&ram_start);
	APP_ERROR_CHECK(err_code);

	// Register a handler for BLE events.
	NRF_SDH_BLE_OBSERVER(m_ble_observer, APP_BLE_OBSERVER_PRIO, ble_evt_handler, NULL);
}


/**@brief Function for the Peer Manager initialization.
*/
static void peer_manager_init(void)
{
	ble_gap_sec_params_t sec_param;
	ret_code_t           err_code;

	err_code = pm_init();
	APP_ERROR_CHECK(err_code);

	memset(&sec_param, 0, sizeof(ble_gap_sec_params_t));

	// Security parameters to be used for all security procedures.
	sec_param.bond           = SEC_PARAM_BOND;
	sec_param.mitm           = SEC_PARAM_MITM;
	sec_param.lesc           = SEC_PARAM_LESC;
	sec_param.keypress       = SEC_PARAM_KEYPRESS;
	sec_param.io_caps        = SEC_PARAM_IO_CAPABILITIES;
	sec_param.oob            = SEC_PARAM_OOB;
	sec_param.min_key_size   = SEC_PARAM_MIN_KEY_SIZE;
	sec_param.max_key_size   = SEC_PARAM_MAX_KEY_SIZE;
	sec_param.kdist_own.enc  = 1;
	sec_param.kdist_own.id   = 1;
	sec_param.kdist_peer.enc = 1;
	sec_param.kdist_peer.id  = 1;

	err_code = pm_sec_params_set(&sec_param);
	APP_ERROR_CHECK(err_code);

	err_code = pm_register(pm_evt_handler);
	APP_ERROR_CHECK(err_code);
}


/**@brief Clear bond information from persistent storage.
*/
static void delete_bonds(void)
{
	ret_code_t err_code;

	NRF_LOG_INFO("Erase bonds!");

	err_code = pm_peers_delete();
	APP_ERROR_CHECK(err_code);
}


/**@brief Function for handling events from the BSP module.
 *
 * @param[in]   event   Event generated when button is pressed.
 */
static void bsp_event_handler(bsp_event_t event)
{
	ret_code_t err_code;

	switch (event)
	{
		case BSP_EVENT_SLEEP:
			sleep_mode_enter();
			break; // BSP_EVENT_SLEEP

		case BSP_EVENT_DISCONNECT:
			err_code = sd_ble_gap_disconnect(m_conn_handle,
					BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
			if (err_code != NRF_ERROR_INVALID_STATE)
			{
				APP_ERROR_CHECK(err_code);
			}
			break; // BSP_EVENT_DISCONNECT

		case BSP_EVENT_WHITELIST_OFF:
			if (m_conn_handle == BLE_CONN_HANDLE_INVALID)
			{
				err_code = ble_advertising_restart_without_whitelist(&m_advertising);
				if (err_code != NRF_ERROR_INVALID_STATE)
				{
					APP_ERROR_CHECK(err_code);
				}
			}
			break; // BSP_EVENT_KEY_0

		default:
			break;
	}
}


/**@brief Function for initializing the Advertising functionality.
*/
static void advertising_init(void)
{
	ret_code_t             err_code;
	ble_advertising_init_t init;

	memset(&init, 0, sizeof(init));

	init.advdata.name_type               = BLE_ADVDATA_FULL_NAME;
	init.advdata.include_appearance      = true;
	init.advdata.flags                   = BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE;
	init.advdata.uuids_complete.uuid_cnt = sizeof(m_adv_uuids) / sizeof(m_adv_uuids[0]);
	init.advdata.uuids_complete.p_uuids  = m_adv_uuids;

	init.config.ble_adv_fast_enabled  = true;
	init.config.ble_adv_fast_interval = APP_ADV_INTERVAL;
	init.config.ble_adv_fast_timeout  = APP_ADV_DURATION;

	init.config.ble_adv_slow_enabled  = true;
	init.config.ble_adv_slow_interval = APP_ADV_INTERVAL_SLOW;
	init.config.ble_adv_slow_timeout  = APP_ADV_DURATION_SLOW;

	init.evt_handler = on_adv_evt;

	err_code = ble_advertising_init(&m_advertising, &init);
	APP_ERROR_CHECK(err_code);

	ble_advertising_conn_cfg_tag_set(&m_advertising, APP_BLE_CONN_CFG_TAG);
}


/**@brief Function for initializing buttons and leds.
 */
static void buttons_leds_init(void)
{
	ret_code_t err_code;

	err_code = bsp_init(BSP_INIT_LEDS, bsp_event_handler);
	APP_ERROR_CHECK(err_code);

	leds_init();
	buttons_init(cb_buttons);
}


/**@brief Function for initializing the nrf log module.
*/
static void log_init(void)
{
	ret_code_t err_code = NRF_LOG_INIT(NULL);
	APP_ERROR_CHECK(err_code);

	NRF_LOG_DEFAULT_BACKENDS_INIT();
}


/**@brief Function for initializing power management.
*/
static void power_management_init(void)
{
	ret_code_t err_code;
	err_code = nrf_pwr_mgmt_init();
	APP_ERROR_CHECK(err_code);
}


/**@brief Function for handling the idle state (main loop).
 *
 * @details If there is no pending log operation, then sleep until next the next event occurs.
 */
static void idle_state_handle(void)
{
	if (NRF_LOG_PROCESS() == false)
	{
		nrf_pwr_mgmt_run();
	}
}


/**@brief Function for starting advertising.
*/
static void advertising_start(bool erase_bonds)
{
	if (erase_bonds == true)
	{
		delete_bonds();
		// Advertising is started by PM_EVT_PEERS_DELETED_SUCEEDED event
	}
	else if (!m_ble_enabled)
	{
		// Bluetooth is switched off in the menu: no advertising
	}
	else
	{
		ret_code_t err_code = ble_advertising_start(&m_advertising, BLE_ADV_MODE_FAST);

		APP_ERROR_CHECK(err_code);
	}
}


/**@brief Initialize GPIOs not controlled by any module, but used by the bootloader.
*/
static void gpio_init(void)
{
	nrf_gpio_cfg_default(PIN_LED_RED);
	nrf_gpio_cfg_default(PIN_LED_GREEN);
	nrf_gpio_cfg_default(PIN_LED_BLUE);
	nrf_gpio_cfg_default(PIN_BUTTON_1);
	//nrf_gpio_cfg_default(PIN_BUTTON_2); // not sure about this, because it is the reset pin
	nrf_gpio_cfg_default(PIN_BUTTON_3);
}


/**@brief Load and apply the initial state of RX and TX.
 */
static void apply_startup_settings(void)
{
	uint32_t aprs_flags = aprs_get_config_flags();

	// quick workaround: use the menusystem callback to enable RX or TX because
	// it provides the exact functionality that is needed. This should probably
	// be refactored at some point (see also cb_buttons).
	if(aprs_flags & APRS_FLAG_STARTUP_RX_ON) {
		cb_menusystem(MENUSYSTEM_EVT_RX_ENABLE, NULL);
	}

	if(aprs_flags & APRS_FLAG_STARTUP_TX_ON) {
		cb_menusystem(MENUSYSTEM_EVT_TRACKER_ENABLE, NULL);
	}

	// "Keep GNSS powered" survives shutdown and reset. The flag is already set,
	// so this does not write to flash again.
	if(aprs_flags & APRS_FLAG_STARTUP_GNSS_KEEP) {
		cb_menusystem(MENUSYSTEM_EVT_GNSS_WARMUP_ENABLE, NULL);
	}

	// Bluetooth switched off in the menu stays off (advertising is not started)
	if(aprs_flags & APRS_FLAG_STARTUP_BLE_OFF) {
		m_ble_enabled = false;
		m_advertising.adv_modes_config.ble_adv_on_disconnect_disabled = true;
	}

	// a track recording that continues after a reset needs the GNSS
	gnss_power_update();
}


/**@brief Function for application main entry.
*/
int main(void)
{

	// Initialize.
	log_init();
	gpio_init();
	timers_init();
	power_management_init();

	// settings set some values in this module, so we must initialize it first.
	aprs_init();

	// load the settings (must be done before peer_manager_init()!)
	settings_init(cb_settings);

	ble_stack_init();
	gap_params_init();
	gatt_init();
	advertising_init();
	services_init();
	conn_params_init();
	peer_manager_init();

	buttons_leds_init();

	periph_pwr_init();
	time_base_init();
	wall_clock_init();
	epaper_init();
	gps_init(cb_gps);
	gps_reset();
	lora_init(cb_lora);
	tracker_init(cb_tracker);
	APP_ERROR_CHECK(bme280_init(cb_bme280));

	voltage_monitor_init(cb_voltage_monitor);

	menusystem_init(cb_menusystem);

	messages_init(&m_messages_io, message_number_seed());

	// the message log in flash: restores the messages kept before the restart
	{
		ret_code_t log_err = msglog_flash_init();
		if(log_err == NRF_SUCCESS) {
			msglog_init(&msglog_nrf_flash);
		} else {
			NRF_LOG_ERROR("message log not available: 0x%08x", log_err);
		}
	}
	m_msg_initialized = true;
	messages_restore_saved();

	// the track log in flash (a recording continues after a reset)
	{
		ret_code_t trk_err = tracklog_flash_init();
		if(trk_err == NRF_SUCCESS) {
			tracklog_init(&tracklog_nrf_flash);
		} else {
			NRF_LOG_ERROR("track log not available: 0x%08x", trk_err);
		}
	}

	// Start execution.
	NRF_LOG_INFO("LoRa-APRS started.");
	application_timers_start();

	voltage_monitor_start(VOLTAGE_MONITOR_INTERVAL_IDLE);

	// Initial APRS setup (values not read from flash only)
	aprs_set_dest(APRS_DESTINATION);

	// reset and configure the LoRa module once to ensure proper standby mode.
	// Once the configured-idle state is reached, the module is powered off
	// again.
	APP_ERROR_CHECK(lora_power_on());

	// load and apply the initial RX/TX state
	apply_startup_settings();

	aprs_clear_path();
	aprs_add_path("WIDE1-1");

	m_display_state = DISP_STATE_STARTUP;
	redraw_display(true);

	bool first_redraw = true;

	// Enter main loop.
	for (;;)
	{
		if(m_epaper_update_requested && !epaper_is_busy()) {
			m_epaper_update_requested = false;

			if(first_redraw) {
				first_redraw = false;

				bool erase_bonds = buttons_button_is_pressed(BUTTONS_BTN_1);
				advertising_start(erase_bonds);
			}

			if((m_shutdown_flags & SHUTDOWN_FLAG_INITIATED) == 0
					|| (m_shutdown_flags & SHUTDOWN_FLAG_DISPLAY_LOCKED) == 0) {
				// lock display redraws after shutdown was initiated
				m_shutdown_flags |= SHUTDOWN_FLAG_DISPLAY_LOCKED;

				redraw_display(m_epaper_force_full_refresh);
				m_epaper_force_full_refresh = false;

				if(m_display_state == DISP_STATE_CIRCLES && !menusystem_is_active()) {
					circles_note_drawn();
				}
			}
		} else if(((m_shutdown_flags & SHUTDOWN_FLAG_DISPLAY_LOCKED) != 0) && !epaper_is_busy()) {
			m_shutdown_flags |= SHUTDOWN_FLAG_DISPLAY_CLEARED;
		}

		// handle shutdown (after the message and track logs are written, at most 5 s)
		if(m_shutdown_flags == SHUTDOWN_FLAG_ALL_SET
				&& ((msglog_idle() && tracklog_idle()) || time_base_get() - m_shutdown_start >= 5000)) {
			sleep_mode_enter();
		}

		// track points and markers into the flash
		{
			CRITICAL_REGION_ENTER();
			tracklog_process();
			CRITICAL_REGION_EXIT();
		}

		epaper_loop();
		gps_loop();
		lora_loop();
		bme280_loop();

		if(m_messages_tick) {
			m_messages_tick = false;
			process_messages();
			process_deferred_stores();
		}

		process_bootloader_request();

		idle_state_handle();
	}
}


/**
 * @}
 */
