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
 * Screen renderer: draws every screen and menu of the firmware with the real
 * display code (src/display.c, src/menusystem.c) into PNG files.
 *
 *   render_screens <output dir>
 *
 * <output dir>/raw/<name>.png  200x200, black and white (like doc/screenshots/rendered/raw)
 * <output dir>/<name>.png      400x400, e-paper colours, for documentation
 *
 * All callsigns and positions are made up.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <math.h>
#include <zlib.h>

#include "epaper.h"
#include "aprs.h"
#include "nmea.h"
#include "menusystem.h"
#include "display.h"
#include "wall_clock.h"
#include "wx_calib.h"
#include "messages.h"
#include "stations.h"

extern uint8_t  g_fb[EPAPER_HEIGHT][EPAPER_WIDTH];
extern uint64_t g_time_ms;

/* ---------- globals that live in main.c in the firmware ---------- */

uint16_t m_bat_millivolt = 3950;
uint8_t  m_bat_percent = 78;
bool     m_lora_rx_busy = false;
bool     m_lora_tx_busy = false;
bool     m_lora_rx_active = true;
bool     m_tracker_active = true;
bool     m_gnss_keep_active = false;
char     m_passkey[6] = {'4', '2', '2', '3', '0', '5'};
nmea_data_t m_nmea_data;
bool     m_ble_enabled = true;
uint8_t  m_backlight_mode = 0;
bool     m_nmea_has_position = true;
aprs_rx_raw_data_t m_last_undecodable_data = {"Th1s i5 pret7y b0rken!", 22, -120.0f, -10.23f, -42.0f};
uint64_t m_last_undecodable_timestamp = 0;
uint8_t  m_display_rx_index = 0;
uint8_t  m_display_msg_page = 0;
display_state_t m_display_state = DISP_STATE_STARTUP;

const char* nmea_fix_type_to_string(uint8_t fix_type)
{
	switch(fix_type) {
		case NMEA_FIX_TYPE_NONE: return "none";
		case NMEA_FIX_TYPE_2D:   return "2D";
		case NMEA_FIX_TYPE_3D:   return "3D";
		default:                 return NULL;
	}
}

const char* nmea_sys_id_to_short_name(uint8_t sys_id)
{
	switch(sys_id) {
		case NMEA_SYS_ID_INVALID: return "unk";
		case NMEA_SYS_ID_GPS:     return "GPS";
		case NMEA_SYS_ID_GLONASS: return "GLO";
		case NMEA_SYS_ID_GALILEO: return "GAL";
		case NMEA_SYS_ID_BEIDOU:  return "BD";
		case NMEA_SYS_ID_QZSS:    return "QZ";
		case NMEA_SYS_ID_NAVIC:   return "NAV";
		default:                  return NULL;
	}
}

ret_code_t epaper_update(bool full_refresh) { (void)full_refresh; return NRF_SUCCESS; }
uint32_t tracker_get_tx_counter(void) { return 1234; }

static void cb_menusystem(menusystem_evt_t evt, const menusystem_evt_data_t *data)
{
	(void)evt;
	(void)data;
}

/* ---------- messages: fake radio ---------- */

static uint32_t g_unix;

static void io_own_call(char *buf, size_t len) { snprintf(buf, len, "N0CALL-7"); }
static ret_code_t io_transmit(const char *to, const char *text, const char *no) { (void)to; (void)text; (void)no; return NRF_SUCCESS; }
static bool io_unix_time(uint32_t *t) { *t = g_unix; return true; }
static const messages_io_t m_io = {io_own_call, io_transmit, io_unix_time};

static void rx_text(const char *tnc2)
{
	uint8_t frame[256] = {'<', 0xFF, 0x01};
	size_t n = strlen(tnc2);
	memcpy(frame + 3, tnc2, n);
	messages_on_rx(frame, n + 3, g_time_ms);
}

/* ---------- PNG output ---------- */

static void put32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }

static void write_chunk(FILE *f, const char *type, const uint8_t *data, uint32_t len)
{
	uint8_t hdr[8];
	put32(hdr, len);
	memcpy(hdr + 4, type, 4);
	fwrite(hdr, 1, 8, f);
	if(len) {
		fwrite(data, 1, len, f);
	}
	uint32_t crc = crc32(0, (const Bytef*)type, 4);
	crc = crc32(crc, data, len);
	uint8_t c[4];
	put32(c, crc);
	fwrite(c, 1, 4, f);
}

/* scale 1: plain black/white; scale 2: e-paper colours */
static void save_png(const char *path, int scale)
{
	const int w = EPAPER_WIDTH * scale, h = EPAPER_HEIGHT * scale;
	const uint8_t paper[3] = {226, 226, 218}, ink[3] = {38, 38, 38};
	size_t row = 1 + (size_t)w * 3;
	uint8_t *raw = malloc(row * h);

	for(int y = 0; y < h; y++) {
		uint8_t *r = raw + row * y;
		r[0] = 0; // no filter
		for(int x = 0; x < w; x++) {
			bool white = g_fb[y / scale][x / scale];
			const uint8_t *c;
			static const uint8_t bw_white[3] = {255, 255, 255}, bw_black[3] = {0, 0, 0};
			if(scale == 1) {
				c = white ? bw_white : bw_black;
			} else {
				c = white ? paper : ink;
			}
			memcpy(r + 1 + x * 3, c, 3);
		}
	}

	uLongf zlen = compressBound(row * h);
	uint8_t *z = malloc(zlen);
	compress2(z, &zlen, raw, row * h, 9);

	FILE *f = fopen(path, "wb");
	if(!f) {
		perror(path);
		exit(1);
	}
	static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
	fwrite(sig, 1, 8, f);
	uint8_t ihdr[13];
	put32(ihdr, w);
	put32(ihdr + 4, h);
	ihdr[8] = 8;  // bit depth
	ihdr[9] = 2;  // RGB
	ihdr[10] = ihdr[11] = ihdr[12] = 0;
	write_chunk(f, "IHDR", ihdr, 13);
	write_chunk(f, "IDAT", z, (uint32_t)zlen);
	write_chunk(f, "IEND", NULL, 0);
	fclose(f);

	free(z);
	free(raw);
}

static const char *g_out = "out";

static void shot(const char *name)
{
	char path[512];

	redraw_display(true);

	snprintf(path, sizeof(path), "%s/raw/%s.png", g_out, name);
	save_png(path, 1);
	snprintf(path, sizeof(path), "%s/%s.png", g_out, name);
	save_png(path, 2);
	printf("  %s\n", name);
}

static void menu_steps(int next, bool confirm)
{
	for(int i = 0; i < next; i++) {
		menusystem_input(MENUSYSTEM_INPUT_NEXT);
	}
	if(confirm) {
		menusystem_input(MENUSYSTEM_INPUT_CONFIRM);
	}
}

/* ---------- scene ---------- */

#define KM_LAT  (1.0f / 111.2f)
#define KM_LON  (1.0f / (111.2f * 0.6463f)) // at 49.72 deg N

static void setup(void)
{
	const uint32_t now = 1796477720UL; // 5 Dec 2026, 13:35:20 UTC = 14:35 CET

	// clock: UNIX time = time base / 1000
	g_time_ms = 0;
	wall_clock_init();
	g_time_ms = (uint64_t)now * 1000ULL;
	wall_clock_set_timezone(60, WALL_CLOCK_DST_EU);

	// own position and GNSS state
	memset(&m_nmea_data, 0, sizeof(m_nmea_data));
	m_nmea_data.lat = 49.7225f;
	m_nmea_data.lon = 11.0568f;
	m_nmea_data.altitude = 312.0f;
	m_nmea_data.pos_valid = true;
	m_nmea_data.speed = 1.4f;
	m_nmea_data.heading = 220.0f;
	m_nmea_data.speed_heading_valid = true;
	m_nmea_data.fix_info[0] = (nmea_fix_info_t){NMEA_SYS_ID_GPS, NMEA_FIX_TYPE_3D, true, 7};
	m_nmea_data.fix_info[1] = (nmea_fix_info_t){NMEA_SYS_ID_GLONASS, NMEA_FIX_TYPE_3D, true, 4};
	m_nmea_data.fix_info[2] = (nmea_fix_info_t){NMEA_SYS_ID_BEIDOU, NMEA_FIX_TYPE_3D, true, 6};
	{
		static const int8_t bd_snr[] = {38, 35, 31, 29, 27, 24, -1, -1, -1};
		for(unsigned i = 0; i < sizeof(bd_snr); i++) {
			m_nmea_data.sat_info_beidou[i].sat_id = 19 + i;
			m_nmea_data.sat_info_beidou[i].snr = bd_snr[i];
		}
		m_nmea_data.sat_info_count_beidou = sizeof(bd_snr);
	}
	static const int8_t gps_snr[] = {31, 28, 25, 22, 19, 35, 27, 0, -1, -1};
	for(uint8_t i = 0; i < sizeof(gps_snr); i++) {
		m_nmea_data.sat_info_gps[i].sat_id = 3 + 2 * i;
		m_nmea_data.sat_info_gps[i].snr = gps_snr[i];
	}
	m_nmea_data.sat_info_count_gps = sizeof(gps_snr);
	static const int8_t glo_snr[] = {24, 30, 21, 26, -1};
	for(uint8_t i = 0; i < sizeof(glo_snr); i++) {
		m_nmea_data.sat_info_glonass[i].sat_id = 65 + i;
		m_nmea_data.sat_info_glonass[i].snr = glo_snr[i];
	}
	m_nmea_data.sat_info_count_glonass = sizeof(glo_snr);
	m_nmea_data.pdop = 1.6f;
	m_nmea_data.hdop = 0.9f;
	m_nmea_data.vdop = 1.3f;

	// APRS
	aprs_init();
	aprs_set_source("N0CALL-7");
	aprs_set_dest("APZTKN"); // the TOCALL of the fork (src/config.h)
	aprs_set_icon('/', 'b');

	// received packets (frames from test/display)
	aprs_frame_t frame;
	aprs_rx_raw_data_t raw = {"", 0, -23.0f, 10.0f, -142.0f};
	static const char *frames[] = {
		"<\xff\001DB1xx-7>APLT00,WIDE1-1,qAU,DB0FOR-10:!4941.00NL01049.00E>276/030/A=000872 !wp$!",
		"<\xff\001DO9xx-9>APLC12,qAR,DB0REN:!/57A'QIA4>I1QLoRa-System; more text added for testing",
	};
	static const uint32_t ages[] = {2400, 75};
	for(int i = 0; i < 2; i++) {
		size_t len = strlen(frames[i]);
		memcpy(raw.data, frames[i], len);
		raw.data_len = len;
		if(aprs_parse_frame((const uint8_t*)frames[i], len, &frame)) {
			aprs_rx_history_insert(&frame, &raw, now - ages[i], true, 255);
		}
	}
	m_last_undecodable_timestamp = now - 600;

	menusystem_init(cb_menusystem);

	// sensor correction: the table of web/calibration-tracker-2026-12-05.json, fully warmed up
	static const uint8_t calib[] = {
		1, 7, 3, 20,
		0xA0, 0xFE, 0x6E, 0xFD, 0x64, 0x00, 0x52, 0xFE,
		0x6C, 0x04, 0x96, 0xFE, 0x64, 0x00, 0x52, 0xFE,
		0x96, 0x0A, 0xCA, 0xFE, 0x64, 0x00, 0x52, 0xFE,
	};
	wx_calib_set(calib, sizeof(calib));
	wx_calib_set_heating(true, g_time_ms - 3ULL * 3600ULL * 1000ULL);

	// Circles: rings at 10 and 25 km, stations of the last 60 minutes
	static const uint8_t circles[12] = {2, 0, 60, 0, 100, 0, 250, 0, 0, 0, 0, 0};
	circles_set_setting(circles, sizeof(circles));

	struct { const char *call; float km; float bearing; uint32_t age_min; } st[] = {
		{"DK5XX",    33.0f, 100.0f, 41},  // beyond the scale
		{"DL3XX-10", 22.0f, 190.0f, 25},
		{"DG7XX-5",  18.0f, 315.0f, 12},
		{"DB1XX-7",  12.0f,  40.0f,  6},
		{"DO9XX-9",   5.0f, 270.0f,  2},
		{"DO1XX-1",   0.01f, 60.0f,  1},  // next to us: drawn just outside the own-position cross
	};
	for(unsigned i = 0; i < sizeof(st) / sizeof(st[0]); i++) {
		float b = st[i].bearing * 3.14159265f / 180.0f;
		float dn = st[i].km * cosf(b), de = st[i].km * sinf(b);
		stations_update(st[i].call, m_nmea_data.lat + dn * KM_LAT, m_nmea_data.lon + de * KM_LON,
				g_time_ms - st[i].age_min * 60000ULL);
	}

	// messages, oldest first (10 messages = 3 pages: the scroll bar shows the position)
	messages_init(&m_io, 41);
	uint32_t seq;
	{
		static const char *older[] = {
			"DG7XX-5>APLT00,WIDE1-1::N0CALL-7 :Morning, anyone on the summit?{3",
			"DK5XX>APLT00,WIDE1-1::N0CALL-7 :Rain expected after 3 pm{4",
			"DG7XX-5>APLT00,WIDE1-1::N0CALL-7 :Thanks, heading down{5",
			"DK5XX>APLT00,WIDE1-1::N0CALL-7 :Repeater test, please ignore{6",
			"DL3XX-10>APLT00,WIDE1-1::N0CALL-7 :Battery low, QRT soon{7",
			"DO9XX-9>APLT00,WIDE1-1::N0CALL-7 :Back on the air{8",
		};
		for(unsigned i = 0; i < sizeof(older) / sizeof(older[0]); i++) {
			g_unix = now - 7200 + i * 600;
			rx_text(older[i]);
			messages_loop(g_time_ms + 2000);
		}
	}
	g_unix = now - 900;
	rx_text("DL3XX-10>APLT00,WIDE1-1::N0CALL-7 :73 de DL3XX, see you on Sunday{12");
	messages_loop(g_time_ms + 2000);
	g_unix = now - 240;
	rx_text("DB1XX-7>APLT00,WIDE1-1::N0CALL-7 :Coffee at the trailhead?{A3");
	messages_loop(g_time_ms + 2000);
	g_unix = now - 180;
	messages_send("DB1XX-7", "Sure, 15 minutes", g_time_ms, &seq);
	messages_loop(g_time_ms);
	rx_text("DB1XX-7>APLT00,WIDE1-1::N0CALL-7 :ack42");
	g_unix = now - 60;
	messages_send("DO9XX-9", "QRV on 434.855?", g_time_ms, &seq);
	messages_loop(g_time_ms);
	messages_loop(g_time_ms + 31000);
}

int main(int argc, char **argv)
{
	if(argc > 1) {
		g_out = argv[1];
	}

	setup();
	printf("rendering to %s\n", g_out);

	const struct { display_state_t state; const char *name; } screens[] = {
		{DISP_STATE_STARTUP,            "01_startup"},
		{DISP_STATE_GPS,                "02_gnss_status"},
		{DISP_STATE_TRACKER,            "03_tracker"},
		{DISP_STATE_LORA_RX_OVERVIEW,   "04_rx_overview"},
		{DISP_STATE_LORA_PACKET_DETAIL, "05_rx_detail"},
		{DISP_STATE_CLOCK_BME280,       "06_clock_weather"},
		{DISP_STATE_CIRCLES,            "07_circles"},
		{DISP_STATE_MESSAGES,           "08_messages"},
		{DISP_STATE_PASSKEY,            "09_passkey"},
	};
	for(unsigned i = 0; i < sizeof(screens) / sizeof(screens[0]); i++) {
		m_display_state = screens[i].state;
		shot(screens[i].name);
	}

	m_display_state = DISP_STATE_GPS;

	menusystem_enter();
	shot("10_menu_main");

	menusystem_enter();
	menu_steps(4, true);   // Settings
	menu_steps(3, false);  // select "Light"
	shot("11_menu_gnss");

	menusystem_enter();
	menu_steps(4, true);   // Settings
	menu_steps(2, true);   // Device config
	menu_steps(3, false);  // select "Time zone"
	shot("23_menu_device");

	menusystem_enter();
	menu_steps(4, true);   // Settings
	menu_steps(1, true);   // APRS Config
	shot("12_menu_aprs");
	menu_steps(4, true);   // Advanced
	menu_steps(6, false);  // select "Comment"
	shot("13_menu_aprs_advanced");

	menusystem_enter();
	menu_steps(5, true);   // Info
	shot("14_menu_info");

	menusystem_enter();
	menu_steps(3, true);   // Track
	menu_steps(1, false);  // select "Recording"
	shot("21_menu_track");
	menu_steps(1, true);   // Tracks
	menu_steps(2, true);   // the second track pressed once: "press again"
	shot("22_menu_tracks");
	menu_steps(0, false);

	menusystem_enter();
	menu_steps(0, true);   // Exit

	m_display_state = DISP_STATE_BOOTLOADER;
	shot("15_bootloader");

	display_set_units(DISPLAY_UNITS_IMPERIAL);
	m_display_state = DISP_STATE_CLOCK_BME280;
	shot("16_clock_weather_imperial");
	m_display_state = DISP_STATE_CIRCLES;
	shot("17_circles_imperial");
	m_display_state = DISP_STATE_TRACKER;
	shot("18_tracker_imperial");
	display_set_units(DISPLAY_UNITS_METRIC);

	display_set_inverted(true);
	m_display_state = DISP_STATE_STARTUP;
	shot("19_startup_inverted");
	m_display_state = DISP_STATE_CIRCLES;
	shot("20_circles_inverted");
	display_set_inverted(false);

	// Circles zoomed by touching: 140 % and 200 %, then back to 100 %
	m_display_state = DISP_STATE_CIRCLES;
	display_circles_zoom_step();
	display_circles_zoom_step();
	shot("24_circles_zoom_140");
	display_circles_zoom_step();
	display_circles_zoom_step();
	display_circles_zoom_step();
	shot("25_circles_zoom_200");
	display_circles_zoom_step();

	// a long message text scrolled a few steps (it scrolls by itself)
	m_display_state = DISP_STATE_MESSAGES;
	redraw_display(true);
	display_messages_scroll_set(3);
	shot("26_messages_scrolled");
	display_messages_scroll_set(0);

	return 0;
}
