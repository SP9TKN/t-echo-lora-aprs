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

#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

#include "aprs.h"
#include "menusystem.h"
#include "nmea.h"
#include "tracker.h"
#include "utils.h"
#include "wall_clock.h"
#include "bme280.h"
#include "wx_calib.h"
#include "stations.h"
#include "messages.h"
#include "time_base.h"
#include "beacon.h"
#include "tracklog.h"

#include "epaper.h"

#include "display.h"

#define PROGMEM
#include "fonts/Font_DIN1451Mittel_10.h"
#include "fonts/Org_01.h"

#ifdef STARTUP_LOGO
/* Another picture on the start screen, for a private build (build_win.ps1 -ExtraCFlags
 * "-DSTARTUP_LOGO -I<folder>"): startup_logo.h in that folder provides startup_logo_draw(),
 * which draws above y = 135 instead of the kick scooter. */
#include "startup_logo.h"
#endif

// all "extern" variables come from main.c

extern nmea_data_t m_nmea_data;
extern bool m_nmea_has_position;

extern bool m_lora_rx_active;
extern bool m_tracker_active;
extern bool m_gnss_keep_active;

extern display_state_t m_display_state;

extern bool m_lora_rx_busy;
extern bool m_lora_tx_busy;

extern uint8_t  m_bat_percent;
extern uint16_t m_bat_millivolt;

extern aprs_rx_raw_data_t m_last_undecodable_data;
extern uint64_t m_last_undecodable_timestamp;

extern uint8_t m_display_rx_index;
extern uint8_t m_display_msg_page;

extern char m_passkey[6];

#define MESSAGES_PER_PAGE 4

/* ---------- units (metric / imperial) ---------- */

#define M_PER_MI   1609.344f
#define FT_PER_M   3.28084f

static uint8_t m_units = DISPLAY_UNITS_METRIC;

void display_set_units(uint8_t units)
{
	m_units = (units == DISPLAY_UNITS_IMPERIAL) ? DISPLAY_UNITS_IMPERIAL : DISPLAY_UNITS_METRIC;
}

uint8_t display_get_units(void)
{
	return m_units;
}

static bool m_inverted = false;

// status bar elements that keep the colors of the normal mode when the display is inverted: TX, RX, battery
typedef struct { uint8_t l, t, r, b; } keep_rect_t;
static keep_rect_t m_keep_normal[4];
static uint8_t     m_keep_normal_n = 0;

static void keep_normal(uint8_t l, uint8_t t, uint8_t r, uint8_t b)
{
	if(m_keep_normal_n < sizeof(m_keep_normal) / sizeof(m_keep_normal[0])) {
		m_keep_normal[m_keep_normal_n++] = (keep_rect_t){l, t, r, b};
	}
}

void display_set_inverted(bool inverted)
{
	m_inverted = inverted;
}

bool display_is_inverted(void)
{
	return m_inverted;
}

static bool imperial(void)
{
	return m_units == DISPLAY_UNITS_IMPERIAL;
}

/* altitude, e.g. "312.0 m" / "1023.6 ft" (without unit if unit == false) */
static void format_altitude(char *s, size_t len, float meters, uint8_t decimals, bool unit)
{
	char v[16];
	float value = imperial() ? meters * FT_PER_M : meters;
	if(decimals == 0) {
		snprintf(v, sizeof(v), "%d", (int)(value + ((value >= 0.0f) ? 0.5f : -0.5f)));
	} else {
		format_float(v, sizeof(v), value, decimals);
	}
	if(unit) {
		snprintf(s, len, "%s %s", v, imperial() ? "ft" : "m");
	} else {
		snprintf(s, len, "%s", v);
	}
}

/* short distance for lists: "850m", "1.2km" / "300ft", "12.3mi" */
static void format_distance_short(char *s, size_t len, float meters)
{
	if(imperial()) {
		if(meters < 0.1f * M_PER_MI) {
			snprintf(s, len, "%dft", (int)(meters * FT_PER_M + 0.5f));
		} else {
			format_float(s, len, meters / M_PER_MI, 1);
			strncat(s, "mi", len - strlen(s) - 1);
		}
	} else {
		if(meters < 1000.0f) {
			snprintf(s, len, "%dm", (int)(meters + 0.5f));
		} else {
			format_float(s, len, meters * 1e-3f, 1);
			strncat(s, "km", len - strlen(s) - 1);
		}
	}
}

/* speed from m/s, e.g. "5.0 km/h" / "3.1 mph" */
static void format_speed(char *s, size_t len, float mps, uint8_t decimals)
{
	char v[16];
	format_float(v, sizeof(v), imperial() ? mps * 2.23694f : mps * 3.6f, decimals);
	snprintf(s, len, "%s %s", v, imperial() ? "mph" : "km/h");
}

typedef struct {
	float x;
	float y;
} fpoint_t;

// rotation with precalculated coefficients
static void rotate_coef(fpoint_t *point, float coef_cos, float coef_sin)
{
	float rpoint_x = point->x * coef_cos - point->y * coef_sin;
	float rpoint_y = point->x * coef_sin + point->y * coef_cos;

	point->x = rpoint_x;
	point->y = rpoint_y;
}

#if 0
static void rotate(fpoint_t *point, float angle_rad)
{
	float rot_cos = cosf(angle_rad);
	float rot_sin = sinf(angle_rad);

	rotate_coef(point, rot_cos, rot_sin);
}
#endif

static void scale(fpoint_t *point, float factor)
{
	point->x *= factor;
	point->y *= factor;
}

/* Draws a compass rose with circular outline and a nice arrow.
 *
 * Ascii representation of arrow:
 *      .
 *     /|\
 *    / | \
 *   /_-^-_\
 *  /-     -\
 *
 * */
static void draw_compass_arrow(float course, uint8_t cx, uint8_t cy, uint8_t r, uint8_t color)
{
	// arrow is defined by 4 points, normalized to radius here.

	fpoint_t p1 = { 0.000f, -0.500f}; // bottom (rear center)
	fpoint_t p2 = { 0.000f,  0.800f}; // top (front center)
	fpoint_t p3 = { 0.273f, -0.751f}; // bottom right
	fpoint_t p4 = {-0.273f, -0.751f}; // bottom left

	// rotation coefficients are the same for all points, so we precalculate them.
	float angle_rad = (course + 180.0f) * 3.142f / 180.0f;
	float rot_cos = cosf(angle_rad);
	float rot_sin = sinf(angle_rad);

	// rotate and scale all points
	rotate_coef(&p1, rot_cos, rot_sin);
	scale(&p1, r);

	rotate_coef(&p2, rot_cos, rot_sin);
	scale(&p2, r);

	rotate_coef(&p3, rot_cos, rot_sin);
	scale(&p3, r);

	rotate_coef(&p4, rot_cos, rot_sin);
	scale(&p4, r);

	// draw a line between each combination of points
	epaper_fb_move_to(cx + (int8_t)p1.x, cy + (int8_t)p1.y); // start at bottom center
	epaper_fb_line_to(cx + (int8_t)p3.x, cy + (int8_t)p3.y, color); // line to bottom left
	epaper_fb_line_to(cx + (int8_t)p2.x, cy + (int8_t)p2.y, color); // line to top
	epaper_fb_line_to(cx + (int8_t)p4.x, cy + (int8_t)p4.y, color); // line to bottom right
	epaper_fb_line_to(cx + (int8_t)p1.x, cy + (int8_t)p1.y, color); // line back to bottom center
	epaper_fb_line_to(cx + (int8_t)p2.x, cy + (int8_t)p2.y, color); // inner line to top
}


static void draw_compass(float course, uint8_t cx, uint8_t cy, uint8_t r, uint8_t color)
{
	// draw outline and anchor circles
	epaper_fb_move_to(cx, cy);
	epaper_fb_circle(r, EPAPER_COLOR_BLACK);
	epaper_fb_circle(2, EPAPER_COLOR_BLACK);

	// draw the arrow
	draw_compass_arrow(course, cx, cy, r, color);

	// draw North marker
	epaper_fb_move_to(cx - 5, cy - r + epaper_fb_get_line_height()/3);
	epaper_fb_draw_string("N", color);
}

static int format_timedelta(char *buf, size_t buf_len, uint32_t timedelta)
{
	if(timedelta < 60) {
		return snprintf(buf, buf_len, "%lus", timedelta);
	} else if(timedelta < 360*60) {
		return snprintf(buf, buf_len, "%lum", timedelta/60);
	} else if(timedelta < 72*3600) {
		return snprintf(buf, buf_len, "%luh", timedelta/3600);
	} else {
		return snprintf(buf, buf_len, "%lud", timedelta/86400);
	}
}

/* Text width without the 255 px limit of epaper_fb_calc_text_width(). */
static uint16_t text_width16(const char *s)
{
	char chunk[17];
	uint16_t width = 0;

	while(*s) {
		size_t n = strlen(s);
		if(n > 16) {
			n = 16;
		}
		memcpy(chunk, s, n);
		chunk[n] = '\0';
		width += epaper_fb_calc_text_width(chunk);
		s += n;
	}
	return width;
}


/* Draw a text, shortened with ".." if it is wider than max_w. */
static void draw_text_fit(const char *text, uint8_t x, uint8_t baseline, uint16_t max_w)
{
	char buf[MESSAGES_TEXT_MAX + 3];

	size_t n = strlen(text);
	if(n > MESSAGES_TEXT_MAX) {
		n = MESSAGES_TEXT_MAX;
	}
	memcpy(buf, text, n);
	buf[n] = '\0';

	while(n > 0 && text_width16(buf) > max_w) {
		n--;
		buf[n] = '.';
		buf[n + 1] = '.';
		buf[n + 2] = '\0';
	}

	epaper_fb_move_to(x, baseline);
	epaper_fb_draw_string(buf, EPAPER_COLOR_BLACK);
}


/* Messages screen: long texts scroll (see display_messages_scroll_set()). */
static uint8_t m_msg_scroll_step = 0;
static bool    m_msg_scroll_needed = false;
static bool    m_msg_scroll_at_end = true;

void display_messages_scroll_set(uint8_t step)
{
	m_msg_scroll_step = step;
}

bool display_messages_scroll_needed(void)
{
	return m_msg_scroll_needed;
}

bool display_messages_scroll_at_end(void)
{
	return m_msg_scroll_at_end;
}

/* Like draw_text_fit(), but a text that does not fit starts m_msg_scroll_step * 4
 * characters later (".." in front), until its end is visible. */
static void draw_text_scroll(const char *text, uint8_t x, uint8_t baseline, uint16_t max_w)
{
	char buf[MESSAGES_TEXT_MAX + 5];
	size_t n = strlen(text);
	if(n > MESSAGES_TEXT_MAX) {
		n = MESSAGES_TEXT_MAX;
	}

	memcpy(buf, text, n);
	buf[n] = '\0';
	if(text_width16(buf) <= max_w) {
		epaper_fb_move_to(x, baseline);
		epaper_fb_draw_string(buf, EPAPER_COLOR_BLACK);
		return;
	}

	m_msg_scroll_needed = true;

	// the last start that still shows the end of the text
	size_t last = n;
	while(last > 0) {
		buf[0] = '.';
		buf[1] = '.';
		memcpy(buf + 2, text + last - 1, n - last + 1);
		buf[2 + n - last + 1] = '\0';
		if(text_width16(buf) > max_w) {
			break;
		}
		last--;
	}

	size_t start = (size_t)m_msg_scroll_step * 4;
	if(start >= last) {
		start = last;
	} else {
		m_msg_scroll_at_end = false;
	}

	if(start == 0) {
		draw_text_fit(text, x, baseline, max_w);
		return;
	}

	buf[0] = '.';
	buf[1] = '.';
	memcpy(buf + 2, text + start, n - start);
	buf[2 + n - start] = '\0';
	draw_text_fit(buf, x, baseline, max_w);
}


typedef struct {
	int16_t l, t, r, b;
} box_t;

static bool box_overlaps(const box_t *a, const box_t *b)
{
	return a->l < b->r && b->l < a->r && a->t < b->b && b->t < a->b;
}


static void format_ring_radius(char *s, size_t len, uint16_t radius_100m)
{
	if(imperial()) {
		format_float(s, len, radius_100m * 100.0f / M_PER_MI + 0.05f, 1); // miles, rounded to 0.1
		return;
	}

	if(radius_100m % 10) {
		format_float(s, len, radius_100m * 0.1f, 1);
	} else {
		snprintf(s, len, "%u", (unsigned)(radius_100m / 10));
	}
}


/* "Circles" screen: rings around the own position and the heard stations
 * (north up). The largest ring sets the scale. */
/* filled ring between two radii, e.g. a dark tire */
static void draw_ring(int16_t cx, int16_t cy, int16_t r_in, int16_t r_out)
{
	for(int16_t dy = -r_out; dy <= r_out; dy++) {
		int16_t y = cy + dy;
		if(y < 0 || y >= EPAPER_HEIGHT) {
			continue;
		}
		int16_t xo = (int16_t)(sqrtf((float)(r_out * r_out - dy * dy)) + 0.5f);
		if(dy <= -r_in || dy >= r_in) {
			epaper_fb_fill_rect(cx - xo, y, cx + xo, y, EPAPER_COLOR_BLACK);
		} else {
			int16_t xi = (int16_t)(sqrtf((float)(r_in * r_in - dy * dy)) + 0.5f);
			epaper_fb_fill_rect(cx - xo, y, cx - xi, y, EPAPER_COLOR_BLACK);
			epaper_fb_fill_rect(cx + xi, y, cx + xo, y, EPAPER_COLOR_BLACK);
		}
	}
}


/* line w pixels thick, e.g. a dark frame tube (only on the start screen) */
static void __attribute__((unused)) thick_line(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t w)
{
	for(int16_t ox = 0; ox < w; ox++) {
		for(int16_t oy = 0; oy < w; oy++) {
			int16_t dx = ox - w / 2, dy = oy - w / 2;
			epaper_fb_move_to(x0 + dx, y0 + dy);
			epaper_fb_line_to(x1 + dx, y1 + dy, EPAPER_COLOR_BLACK);
		}
	}
}


/* filled circle in the given color */
static void draw_disc(int16_t cx, int16_t cy, int16_t r, uint8_t color)
{
	for(int16_t dy = -r; dy <= r; dy++) {
		int16_t xo = (int16_t)(sqrtf((float)(r * r - dy * dy)) + 0.5f);
		epaper_fb_fill_rect(cx - xo, cy + dy, cx + xo, cy + dy, color);
	}
}


static void hline(int16_t x0, int16_t x1, int16_t y, uint8_t color)
{
	epaper_fb_fill_rect(x0, y, x1, y, color);
}


static void seg(int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
	epaper_fb_move_to(x0, y0);
	epaper_fb_line_to(x1, y1, EPAPER_COLOR_BLACK);
}


/* 27 x 14 pictures for the status line, one row per word, the leftmost pixel in bit 26 */

/*
 * ................####.......
 * ..................##.......
 * ............#####.#.#......
 * .##.##############.###.....
 * ..################..##.....
 * ..#####...###############..
 * .##...##.#######...##.#.##.
 * ##.....#########..##.##..##
 * #.....#########...#...#...#
 * #...###.#.........#...##..#
 * #.......#######...#.......#
 * ##.....##.........##.....##
 * .##...##...........##...##.
 * ..#####.............#####..
 */
static const uint32_t m_icon_motorcycle[14] = {
	0x0000780, 0x0000180, 0x0007D40, 0x37FFEE0,
	0x1FFFE60, 0x1F1FFFC, 0x31BF8D6, 0x60FF9B3,
	0x41FF111, 0x4740119, 0x407F101, 0x60C0183,
	0x31800C6, 0x1F0007C,
};

/*
 * ################...........
 * ################...........
 * ################..#####....
 * ################..#..###...
 * ################..#...###..
 * ################..#....###.
 * ################..#########
 * ################..#########
 * ################..#########
 * ####...########...###...###
 * ###.###.###########.###.###
 * ...#####...........#####...
 * ...#####...........#####...
 * ....###.............###....
 */
static const uint32_t m_icon_truck[14] = {
	0x7FFF800, 0x7FFF800, 0x7FFF9F0, 0x7FFF938,
	0x7FFF91C, 0x7FFF90E, 0x7FFF9FF, 0x7FFF9FF,
	0x7FFF9FF, 0x78FF1C7, 0x777FF77, 0x0F800F8,
	0x0F800F8, 0x0700070,
};

static void draw_bits27(int16_t x0, int16_t y0, const uint32_t rows[14])
{
	for(int16_t y = 0; y < 14; y++) {
		for(int16_t x = 0; x < 27; x++) {
			if(rows[y] & (1UL << (26 - x))) {
				epaper_fb_set_pixel(x0 + x, y0 + y, EPAPER_COLOR_BLACK);
			}
		}
	}
}


typedef enum { SYM_ICON_CODE, SYM_ICON_WALK, SYM_ICON_BIKE, SYM_ICON_MOTORCYCLE, SYM_ICON_CAR, SYM_ICON_TRUCK } sym_icon_t;

/* The picture for a map symbol: the symbols of the T-Echo menu (Jogger, Bicycle, Motorcycle, Car,
 * Truck) and their relatives; anything else (Custom) is shown by its code. */
static sym_icon_t symbol_icon(char table, char symbol)
{
	if(table != '/') {
		return SYM_ICON_CODE;
	}
	switch(symbol) {
		case '[': return SYM_ICON_WALK;                       // jogger
		case 'b': return SYM_ICON_BIKE;                       // bicycle
		case '<': return SYM_ICON_MOTORCYCLE;                 // motorcycle
		case '>': case 'j': case 'v': return SYM_ICON_CAR;    // car, jeep, van
		case 'k': case 'u': return SYM_ICON_TRUCK;            // truck, semi truck
		default:  return SYM_ICON_CODE;
	}
}


/* The map symbol in the status line, centered on (cx, cy), at most 31 x 15 pixels, facing right:
 * a jogger, bicycle, motorcycle, car or truck; any other symbol (Custom) as a map pin with the
 * symbol code beside it. */
static void draw_symbol_icon(int16_t cx, int16_t cy)
{
	char table, symbol;
	aprs_get_icon(&table, &symbol);

	switch(symbol_icon(table, symbol)) {
		case SYM_ICON_WALK:
			hline(cx - 1, cx, cy - 7, EPAPER_COLOR_BLACK);                        // head
			epaper_fb_fill_rect(cx - 2, cy - 6, cx + 1, cy - 5, EPAPER_COLOR_BLACK);
			hline(cx - 1, cx, cy - 4, EPAPER_COLOR_BLACK);
			epaper_fb_fill_rect(cx - 1, cy - 3, cx, cy + 2, EPAPER_COLOR_BLACK);  // body
			seg(cx - 1, cy - 2, cx - 4, cy + 1);                                   // arms
			seg(cx - 1, cy - 1, cx - 4, cy + 2);
			seg(cx, cy - 2, cx + 3, cy + 1);
			seg(cx, cy - 1, cx + 3, cy + 2);
			seg(cx - 1, cy + 2, cx - 4, cy + 7);                                   // legs
			seg(cx, cy + 2, cx - 3, cy + 7);
			seg(cx - 1, cy + 2, cx + 2, cy + 7);
			seg(cx, cy + 2, cx + 3, cy + 7);
			break;

		case SYM_ICON_BIKE:
			{
				const int16_t wy = cy + 3; // axles
				draw_ring(cx - 8, wy, 3, 4);                                       // wheels
				draw_ring(cx + 8, wy, 3, 4);
				seg(cx - 8, wy, cx - 1, wy);                                       // frame
				seg(cx - 1, wy, cx + 5, wy - 6);
				seg(cx + 5, wy - 6, cx - 4, wy - 6);
				seg(cx - 4, wy - 6, cx - 8, wy);
				seg(cx - 4, wy - 6, cx - 1, wy);
				seg(cx + 5, wy - 6, cx + 8, wy);                                   // fork
				seg(cx + 5, wy - 6, cx + 5, wy - 9);                               // handlebar
				seg(cx + 4, wy - 9, cx + 7, wy - 9);
				epaper_fb_fill_rect(cx - 6, wy - 8, cx - 3, wy - 7, EPAPER_COLOR_BLACK); // saddle
			}
			break;

		case SYM_ICON_MOTORCYCLE:
			draw_bits27(cx - 13, cy - 6, m_icon_motorcycle);
			break;

		case SYM_ICON_TRUCK:
			draw_bits27(cx - 13, cy - 6, m_icon_truck);
			break;

		case SYM_ICON_CAR:
			for(int16_t i = 0; i < 4; i++) {                                       // cabin
				hline(cx - 4 - i, cx + 4 + i, cy - 6 + i, EPAPER_COLOR_BLACK);
			}
			hline(cx - 9, cx + 10, cy - 2, EPAPER_COLOR_BLACK);                    // bonnet
			epaper_fb_fill_rect(cx - 12, cy - 1, cx + 12, cy + 3, EPAPER_COLOR_BLACK); // body
			hline(cx - 12, cx - 12, cy - 1, EPAPER_COLOR_WHITE);
			hline(cx + 12, cx + 12, cy - 1, EPAPER_COLOR_WHITE);
			for(int16_t i = 0; i < 3; i++) {                                       // windows
				hline(cx - 4 - i, cx - 1, cy - 5 + i, EPAPER_COLOR_WHITE);
				hline(cx + 1, cx + 4 + i, cy - 5 + i, EPAPER_COLOR_WHITE);
			}
			draw_disc(cx - 7, cy + 4, 4, EPAPER_COLOR_WHITE);                      // wheels in their arches
			draw_disc(cx + 7, cy + 4, 4, EPAPER_COLOR_WHITE);
			draw_disc(cx - 7, cy + 4, 3, EPAPER_COLOR_BLACK);
			draw_disc(cx + 7, cy + 4, 3, EPAPER_COLOR_BLACK);
			break;

		default:
			{
				// map pin (9 x 14) and the code, together in the middle
				char code[3] = {table, symbol, '\0'};
				int16_t w = epaper_fb_calc_text_width(code);
				int16_t px = cx - (9 + 2 + w) / 2 + 4;
				draw_ring(px, cy - 3, 2, 4);                                       // head with its hole
				for(int16_t y = cy; y <= cy + 6; y++) {                            // point
					int16_t hw = (3 * (cy + 6 - y) + 3) / 7;
					hline(px - hw, px + hw, y, EPAPER_COLOR_BLACK);
				}
				epaper_fb_move_to(px + 7, cy + 6);
				epaper_fb_draw_string(code, EPAPER_COLOR_BLACK);
			}
			break;
	}
}


/* TX and RX in the status line: capitals of 8 x 6 pixels (bit 7 = left column) */
static const uint8_t m_glyph_t[6] = {0xFF, 0xFF, 0x18, 0x18, 0x18, 0x18};
static const uint8_t m_glyph_x[6] = {0xC3, 0x66, 0x3C, 0x3C, 0x66, 0xC3};
static const uint8_t m_glyph_r[6] = {0xFE, 0xC3, 0xFE, 0xCC, 0xC6, 0xC3};

static void draw_glyph8x6(int16_t x, int16_t y, const uint8_t *rows, uint8_t color)
{
	for(int16_t r = 0; r < 6; r++) {
		for(int16_t c = 0; c < 8; c++) {
			if(rows[r] & (0x80 >> c)) {
				epaper_fb_fill_rect(x + c, y + r, x + c, y + r, color);
			}
		}
	}
}


/* Circles screen zoom: 0 = 100 %, every step 20 % more, up to 200 %. */
static uint8_t m_circles_zoom = 0;
#define CIRCLES_ZOOM_STEPS 6

void display_circles_zoom_step(void)
{
	m_circles_zoom = (uint8_t)((m_circles_zoom + 1) % CIRCLES_ZOOM_STEPS);
}

uint8_t display_circles_zoom_percent(void)
{
	return (uint8_t)(100 + 20 * m_circles_zoom);
}

/* A circle drawn only where it is on the screen below `top` (rings larger than the screen when zoomed). */
static void draw_circle_clipped(int16_t cx, int16_t cy, int16_t r, int16_t top)
{
	int16_t x = r, y = 0, err = 1 - r;
	while(x >= y) {
		const int16_t px[8] = {cx + x, cx + y, cx - y, cx - x, cx - x, cx - y, cx + y, cx + x};
		const int16_t py[8] = {cy + y, cy + x, cy + x, cy + y, cy - y, cy - x, cy - x, cy - y};
		for(uint8_t k = 0; k < 8; k++) {
			if(px[k] >= 0 && px[k] < EPAPER_WIDTH && py[k] > top && py[k] < EPAPER_HEIGHT) {
				epaper_fb_set_pixel((uint8_t)px[k], (uint8_t)py[k], EPAPER_COLOR_BLACK);
			}
		}
		y++;
		if(err < 0) {
			err += 2 * y + 1;
		} else {
			x--;
			err += 2 * (y - x) + 1;
		}
	}
}

/* Height of capital letters above the baseline in the font set now (with the text scale). */
static int16_t font_ascent(const GFXfont *font, uint8_t scale)
{
	return (int16_t)(-font->glyph['W' - font->first].yOffset * scale);
}

static void draw_circles_screen(uint8_t top)
{
	const circles_config_t *cfg = circles_get();
	char s[48];
	char tmp[12];

	// the largest ring fills the height below the status line, a few pixels from the edges;
	// zoomed in, the rings grow and the outer ones leave the screen
	const int16_t cx = EPAPER_WIDTH / 2;
	const int16_t cy = top + (EPAPER_HEIGHT - top) / 2;
	const int16_t r_area = (EPAPER_HEIGHT - top) / 2 - 4;

	float r_max_km = cfg->radius_100m[cfg->n_rings - 1] * 0.1f;
	float px_per_km = (float)r_area / r_max_km * (1.0f + 0.2f * m_circles_zoom);

	for(uint8_t i = 0; i < cfg->n_rings; i++) {
		float rf = cfg->radius_100m[i] * 0.1f * px_per_km + 0.5f;
		if(rf >= 2.0f && rf < 400.0f) {
			draw_circle_clipped(cx, cy, (int16_t)rf, top);
		}
	}

	if(m_circles_zoom) {
		// zoomed in, the rings run through the corners: clear the places of the texts
		epaper_fb_fill_rect(0, top + 1, 62, top + 39, EPAPER_COLOR_WHITE);                         // scale and zoom
		epaper_fb_fill_rect(EPAPER_WIDTH - 14, top + 1, EPAPER_WIDTH - 1, top + 20, EPAPER_COLOR_WHITE); // N
		epaper_fb_fill_rect(0, EPAPER_HEIGHT - 38, 40, EPAPER_HEIGHT - 1, EPAPER_COLOR_WHITE);        // speed
		epaper_fb_fill_rect(EPAPER_WIDTH - 40, EPAPER_HEIGHT - 50, EPAPER_WIDTH - 1, EPAPER_HEIGHT - 1, EPAPER_COLOR_WHITE); // heading
	}

	// legend: ring radii (top left), north (top right)
	s[0] = '\0';
	for(uint8_t i = 0; i < cfg->n_rings; i++) {
		format_ring_radius(tmp, sizeof(tmp), cfg->radius_100m[i]);
		if(i) {
			strcat(s, "/");
		}
		strcat(s, tmp);
	}
	strcat(s, imperial() ? " mi" : " km");

	// the corner beside the largest ring holds about 50 px: otherwise show only the scale (largest ring)
	uint8_t legend_w = epaper_fb_calc_text_width(s);
	if(legend_w > 50) {
		format_ring_radius(tmp, sizeof(tmp), cfg->radius_100m[cfg->n_rings - 1]);
		snprintf(s, sizeof(s), "%s %s", tmp, imperial() ? "mi" : "km");
		legend_w = epaper_fb_calc_text_width(s);
	}
	epaper_fb_move_to(0, top + 16);
	epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

	epaper_fb_move_to(EPAPER_WIDTH - 12, top + 16);
	epaper_fb_draw_string("N", EPAPER_COLOR_BLACK);

	// zoomed in: the factor under the legend
	char zoom_str[8] = "";
	if(m_circles_zoom) {
		snprintf(zoom_str, sizeof(zoom_str), "%u%%", (unsigned)display_circles_zoom_percent());
		epaper_fb_move_to(0, top + 34);
		epaper_fb_draw_string(zoom_str, EPAPER_COLOR_BLACK);
	}

	if(!m_nmea_has_position) {
		const char *t = "No GNSS position";
		epaper_fb_move_to(cx - epaper_fb_calc_text_width(t) / 2, cy + 6);
		epaper_fb_draw_string(t, EPAPER_COLOR_BLACK);
		return;
	}

	// own position
	epaper_fb_move_to(cx - 5, cy);
	epaper_fb_line_to(cx + 5, cy, EPAPER_COLOR_BLACK);
	epaper_fb_move_to(cx, cy - 5);
	epaper_fb_line_to(cx, cy + 5, EPAPER_COLOR_BLACK);

	// areas that labels must not cover
	box_t used[STATIONS_MAX + 8];
	uint8_t n_used = 0;
	used[n_used++] = (box_t){0, top, legend_w + 2, top + 20};
	if(zoom_str[0]) {
		used[n_used++] = (box_t){0, top + 20, epaper_fb_calc_text_width(zoom_str) + 2, top + 38};
	}
	used[n_used++] = (box_t){EPAPER_WIDTH - 14, top, EPAPER_WIDTH, top + 20};
	used[n_used++] = (box_t){cx - 6, cy - 6, cx + 6, cy + 6};
	// own speed (bottom left) and heading (bottom right), drawn after the stations
	char speed_str[16];
	char heading_str[8];
	bool show_arrow = m_nmea_data.speed_heading_valid && m_nmea_data.speed >= 1.0f; // slower: heading is noise

	// the speed in two lines (number above the unit): narrow enough to stay out of the largest ring
	const char *speed_unit = imperial() ? "mph" : "km/h";
	if(m_nmea_data.speed_heading_valid) {
		float v = imperial() ? m_nmea_data.speed * 2.23694f : m_nmea_data.speed * 3.6f;
		snprintf(speed_str, sizeof(speed_str), "%d", (int)(v + 0.5f));
	} else {
		snprintf(speed_str, sizeof(speed_str), "--");
	}

	if(show_arrow) {
		snprintf(heading_str, sizeof(heading_str), "%d", (int)(m_nmea_data.heading + 0.5f) % 360);
	} else {
		snprintf(heading_str, sizeof(heading_str), "---");
	}

	int16_t speed_w = epaper_fb_calc_text_width(speed_str);
	int16_t unit_w = epaper_fb_calc_text_width(speed_unit);
	int16_t heading_w = epaper_fb_calc_text_width(heading_str);

	used[n_used++] = (box_t){0, EPAPER_HEIGHT - 38, (speed_w > unit_w ? speed_w : unit_w) + 4, EPAPER_HEIGHT};
	used[n_used++] = (box_t){EPAPER_WIDTH - 10 - heading_w, EPAPER_HEIGHT - 20, EPAPER_WIDTH, EPAPER_HEIGHT};
	used[n_used++] = (box_t){EPAPER_WIDTH - 32, EPAPER_HEIGHT - 50, EPAPER_WIDTH, EPAPER_HEIGHT - 20}; // arrow

	uint64_t now = time_base_get();

	// station labels: the smallest font, larger when zoomed in (twice the small one, then the normal font)
	const GFXfont *label_font = (m_circles_zoom >= 4) ? &din1451m10pt7b : &Org_01;
	uint8_t label_scale = (m_circles_zoom >= 2 && m_circles_zoom < 4) ? 2 : 1;
	epaper_fb_set_font(label_font);
	epaper_fb_set_text_scale(label_scale);
	const int16_t asc = font_ascent(label_font, label_scale);

	// newest stations first, so their labels win
	for(uint8_t i = 0; i < stations_count(); i++) {
		const station_t *st = stations_get(i);

		if(!st->has_pos || (cfg->max_age_min && (now - st->heard_ms) > (uint64_t)cfg->max_age_min * 60000ULL)) {
			continue;
		}

		float d_km = great_circle_distance_m(m_nmea_data.lat, m_nmea_data.lon, st->lat, st->lon) * 1e-3f;
		float dir = direction_angle(m_nmea_data.lat, m_nmea_data.lon, st->lat, st->lon) * (3.14159265f / 180.0f);

		float rr = d_km * px_per_km;
		bool outside = rr > (float)r_area;
		if(outside) {
			rr = (float)r_area; // beyond the scale: hollow marker on the largest ring
		} else if(rr < 12.0f) {
			// a station right next to us (e.g. our own iGate) would hide under the own-position cross
			// and get no label: move it out in its direction (north if it is at the same spot)
			rr = 12.0f;
		}

		float fx = rr * sinf(dir);
		float fy = rr * cosf(dir);
		int16_t x = cx + (int16_t)(fx + (fx >= 0.0f ? 0.5f : -0.5f));
		int16_t y = cy - (int16_t)(fy + (fy >= 0.0f ? 0.5f : -0.5f));

		if(x < 2 || x > EPAPER_WIDTH - 3 || y < top + 2 || y > EPAPER_HEIGHT - 3) {
			continue;
		}

		if(outside) {
			epaper_fb_draw_rect(x - 2, y - 2, x + 2, y + 2, EPAPER_COLOR_BLACK);
		} else {
			epaper_fb_fill_rect(x - 2, y - 2, x + 2, y + 3, EPAPER_COLOR_BLACK);
		}

		// label above the marker, else right, left or below; skipped if all overlap something
		// (capital letters: `asc` pixels above the baseline)
		int16_t w = epaper_fb_calc_text_width(st->call);
		const int16_t baselines[4] = {y - 5, y + asc / 2, y + asc / 2, y + 5 + asc};
		box_t candidates[4] = {
			{x - w / 2, y - 5 - asc,           x - w / 2 + w, y - 4},
			{x + 4,     y + asc / 2 - asc - 1, x + 4 + w,     y + asc / 2 + 1},
			{x - 4 - w, y + asc / 2 - asc - 1, x - 4,         y + asc / 2 + 1},
			{x - w / 2, y + 4,                 x - w / 2 + w, y + 6 + asc},
		};

		for(uint8_t c = 0; c < 4 && n_used < sizeof(used) / sizeof(used[0]); c++) {
			const box_t *b = &candidates[c];
			bool fits = (b->l >= 0) && (b->r <= EPAPER_WIDTH - 1) && (b->t >= top) && (b->b <= EPAPER_HEIGHT - 1);

			for(uint8_t k = 0; fits && k < n_used; k++) {
				if(box_overlaps(b, &used[k])) {
					fits = false;
				}
			}

			if(fits) {
				epaper_fb_move_to(b->l, baselines[c]);
				epaper_fb_draw_string(st->call, EPAPER_COLOR_BLACK);
				used[n_used++] = *b;
				break;
			}
		}
	}

	epaper_fb_set_text_scale(1);
	epaper_fb_set_font(&din1451m10pt7b);

	epaper_fb_move_to(0, EPAPER_HEIGHT - 21);
	epaper_fb_draw_string(speed_str, EPAPER_COLOR_BLACK);
	epaper_fb_move_to(0, EPAPER_HEIGHT - 4);
	epaper_fb_draw_string(speed_unit, EPAPER_COLOR_BLACK);

	if(show_arrow) {
		draw_compass_arrow(m_nmea_data.heading, EPAPER_WIDTH - 16, EPAPER_HEIGHT - 34, 12, EPAPER_COLOR_BLACK);
	}
	epaper_fb_move_to(EPAPER_WIDTH - 6 - heading_w, EPAPER_HEIGHT - 4);
	epaper_fb_draw_string(heading_str, EPAPER_COLOR_BLACK);
	epaper_fb_move_to(EPAPER_WIDTH - 3, EPAPER_HEIGHT - 15); // degree sign
	epaper_fb_circle(2, EPAPER_COLOR_BLACK);
}


static void format_message_time(char *s, size_t len, const message_t *m)
{
	if(m->time_valid) {
		struct tm t;
		wall_clock_unix_to_local(m->time, &t, NULL, 0);
		snprintf(s, len, "%02d:%02d", t.tm_hour, t.tm_min);
	} else if(m->time == MESSAGES_TIME_UNKNOWN) {
		snprintf(s, len, "--:--"); // from before a restart, without a GNSS time
	} else {
		uint32_t now_s = (uint32_t)(time_base_get() / 1000);
		format_timedelta(s, len, now_s - m->time);
	}
}


/* "Messages" screen: 8 lines = 4 messages of 2 lines each, newest first.
 * Line 1: direction (> sent, < received), call, time, state. Line 2: text. */
static void draw_messages_screen(uint8_t top)
{
	const uint8_t step = 21;
	const uint8_t base = top + 16;
	char s[40];
	char t[16];

	uint8_t count = messages_count();

	m_msg_scroll_needed = false;
	m_msg_scroll_at_end = true;

	if(count == 0) {
		epaper_fb_move_to(0, base);
		epaper_fb_draw_string("No messages yet.", EPAPER_COLOR_BLACK);
		epaper_fb_move_to(0, base + step);
		epaper_fb_draw_string("Send them from", EPAPER_COLOR_BLACK);
		epaper_fb_move_to(0, base + 2 * step);
		epaper_fb_draw_string("the web panel.", EPAPER_COLOR_BLACK);
		epaper_fb_move_to(0, base + 4 * step);
		epaper_fb_draw_string(m_lora_rx_active ? "Receiver: on" : "Receiver: off", EPAPER_COLOR_BLACK);
		return;
	}

	uint8_t pages = (count + MESSAGES_PER_PAGE - 1) / MESSAGES_PER_PAGE;
	uint8_t page = m_display_msg_page % pages;

	// more than one page (touch button): scroll bar at the right edge shows the position
	uint8_t right = EPAPER_WIDTH;
	if(pages > 1) {
		uint8_t y0 = top + 2;
		uint8_t y1 = EPAPER_HEIGHT - 2;
		uint8_t h = (uint8_t)((y1 - y0) / pages);
		if(h < 8) {
			h = 8;
		}
		uint8_t y = (uint8_t)(y0 + (uint16_t)(y1 - y0 - h) * page / (pages - 1));

		epaper_fb_move_to(EPAPER_WIDTH - 2, y0);
		epaper_fb_line_to(EPAPER_WIDTH - 2, y1, EPAPER_COLOR_BLACK | EPAPER_LINE_DRAWING_MODE_DASHED);
		epaper_fb_fill_rect(EPAPER_WIDTH - 4, y, EPAPER_WIDTH - 1, y + h, EPAPER_COLOR_BLACK);
		right = EPAPER_WIDTH - 7;
	}

	for(uint8_t k = 0; k < MESSAGES_PER_PAGE; k++) {
		uint8_t idx = page * MESSAGES_PER_PAGE + k;
		const message_t *m = messages_get(idx);
		if(!m) {
			break;
		}

		uint8_t header_base = base + 2 * k * step;
		uint8_t text_base = header_base + step;

		snprintf(s, sizeof(s), "%c%s", (m->dir == MESSAGES_DIR_OUT) ? '>' : '<', m->peer);
		epaper_fb_move_to(0, header_base);
		epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

		format_message_time(t, sizeof(t), m);
		if(m->dir == MESSAGES_DIR_OUT) {
			switch(m->state) {
				case MESSAGES_STATE_ACKED:    snprintf(s, sizeof(s), "%s ok", t); break;
				case MESSAGES_STATE_REJECTED: snprintf(s, sizeof(s), "%s rej", t); break;
				case MESSAGES_STATE_NO_ACK:   snprintf(s, sizeof(s), "%s fail", t); break;
				default:
					snprintf(s, sizeof(s), "%s %u/%u", t, (unsigned)m->tries, (unsigned)MESSAGES_TX_TRIES);
					break;
			}
		} else {
			snprintf(s, sizeof(s), "%s", t);
		}

		epaper_fb_move_to(right - epaper_fb_calc_text_width(s), header_base);
		epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

		draw_text_scroll(m->text, 0, text_base, right);

		if(k < MESSAGES_PER_PAGE - 1 && messages_get(idx + 1)) {
			epaper_fb_move_to(0, text_base + 5);
			epaper_fb_line_to(right - 1, text_base + 5, EPAPER_COLOR_BLACK | EPAPER_LINE_DRAWING_MODE_DASHED);
		}
	}
}


/**@brief Redraw the e-Paper display.
 */
void redraw_display(bool full_update)
{
	char s[64];
	char tmp1[16], tmp2[16], tmp3[16];

	const aprs_rx_history_t *aprs_history = aprs_get_rx_history();

	uint8_t line_height = epaper_fb_get_line_height();
	uint8_t yoffset = line_height;

	uint64_t unix_now = wall_clock_get_unix();

	// calculate GNSS satellite count
	uint8_t gps_sats_tracked = 0;
	uint8_t glonass_sats_tracked = 0;
	uint8_t beidou_sats_tracked = 0;

	uint8_t gnss_total_sats_used;
	uint8_t gnss_total_sats_tracked;
	uint8_t gnss_total_sats_in_view;

	for(uint8_t i = 0; i < m_nmea_data.sat_info_count_gps; i++) {
		if(m_nmea_data.sat_info_gps[i].snr >= 0) {
			gps_sats_tracked++;
		}
	}

	for(uint8_t i = 0; i < m_nmea_data.sat_info_count_glonass; i++) {
		if(m_nmea_data.sat_info_glonass[i].snr >= 0) {
			glonass_sats_tracked++;
		}
	}

	for(uint8_t i = 0; i < m_nmea_data.sat_info_count_beidou; i++) {
		if(m_nmea_data.sat_info_beidou[i].snr >= 0) {
			beidou_sats_tracked++;
		}
	}

	gnss_total_sats_in_view = m_nmea_data.sat_info_count_gps + m_nmea_data.sat_info_count_glonass
		+ m_nmea_data.sat_info_count_beidou;
	gnss_total_sats_tracked = gps_sats_tracked + glonass_sats_tracked + beidou_sats_tracked;

	gnss_total_sats_used = 0;
	for(uint8_t i = 0; i < NMEA_NUM_FIX_INFO; i++) {
		if(m_nmea_data.fix_info[i].sys_id != NMEA_SYS_ID_INVALID) {
			gnss_total_sats_used += m_nmea_data.fix_info[i].sats_used;
		}
	}

	epaper_fb_clear(EPAPER_COLOR_WHITE);
	m_keep_normal_n = 0;

	// status line
	if(m_display_state != DISP_STATE_STARTUP
			&& m_display_state != DISP_STATE_CLEAR) {
		uint8_t fill_color, line_color;
		uint8_t gwidth, gleft, gright, gbottom, gtop;

		bool gps_active = (m_gnss_keep_active || m_tracker_active);

		// Satellite info box

		if(m_nmea_data.pos_valid && gps_active) {
			fill_color = EPAPER_COLOR_BLACK;
			line_color = EPAPER_COLOR_WHITE;
		} else {
			fill_color = EPAPER_COLOR_WHITE;
			line_color = EPAPER_COLOR_BLACK;
		}

		if(!gps_active) {
			line_color |= EPAPER_LINE_DRAWING_MODE_DASHED;
		}

		gleft = 0;
		gright = 98;
		gbottom = yoffset;
		gtop = yoffset - line_height;

		epaper_fb_fill_rect(gleft, gtop, gright, gbottom, fill_color);
		epaper_fb_draw_rect(gleft, gtop, gright, gbottom, line_color);

		// draw a stilized satellite

		line_color &= (~EPAPER_LINE_DRAWING_MODE_DASHED);

		uint8_t center_x = line_height/2;
		uint8_t center_y = line_height/2;

		// satellite: top-left wing
		epaper_fb_move_to(center_x-1, center_y-1);
		epaper_fb_line_to(center_x-2, center_y-2, line_color);
		epaper_fb_line_to(center_x-3, center_y-1, line_color);
		epaper_fb_line_to(center_x-6, center_y-4, line_color);
		epaper_fb_line_to(center_x-4, center_y-6, line_color);
		epaper_fb_line_to(center_x-1, center_y-3, line_color);
		epaper_fb_line_to(center_x-2, center_y-2, line_color);

		// satellite: bottom-right wing
		epaper_fb_move_to(center_x+1, center_y+1);
		epaper_fb_line_to(center_x+2, center_y+2, line_color);
		epaper_fb_line_to(center_x+3, center_y+1, line_color);
		epaper_fb_line_to(center_x+6, center_y+4, line_color);
		epaper_fb_line_to(center_x+4, center_y+6, line_color);
		epaper_fb_line_to(center_x+1, center_y+3, line_color);
		epaper_fb_line_to(center_x+2, center_y+2, line_color);

		// satellite: body
		epaper_fb_move_to(center_x+1, center_y-3);
		epaper_fb_line_to(center_x+3, center_y-1, line_color);
		epaper_fb_line_to(center_x-1, center_y+3, line_color);
		epaper_fb_line_to(center_x-3, center_y+1, line_color);
		epaper_fb_line_to(center_x+1, center_y-3, line_color);

		// satellite: antenna
		epaper_fb_move_to(center_x-2, center_y+2);
		epaper_fb_line_to(center_x-3, center_y+3, line_color);
		epaper_fb_move_to(center_x-5, center_y+2);
		epaper_fb_line_to(center_x-4, center_y+2, line_color);
		epaper_fb_line_to(center_x-2, center_y+4, line_color);
		epaper_fb_line_to(center_x-2, center_y+5, line_color);

		epaper_fb_move_to(gleft + 22, gbottom - 5);

		snprintf(s, sizeof(s), "%d/%d/%d",
				gnss_total_sats_used, gnss_total_sats_tracked, gnss_total_sats_in_view);

		epaper_fb_draw_string(s, line_color);

		// battery graph
		gwidth = 28;
		gleft = 167;
		gright = gleft + gwidth;
		gbottom = yoffset - 2;
		gtop = yoffset + 4 - line_height;

		epaper_fb_draw_rect(gleft, gtop, gright, gbottom, EPAPER_COLOR_BLACK);

		epaper_fb_fill_rect(
				gleft, gtop,
				gleft + (uint32_t)gwidth * (uint32_t)m_bat_percent / 100UL, gbottom,
				EPAPER_COLOR_BLACK);

		epaper_fb_fill_rect(
				gright, (gtop+gbottom)/2 - 3,
				gright + 3, (gtop+gbottom)/2 + 3,
				EPAPER_COLOR_BLACK);

		// the battery on its white background, the whole height of the status line like TX and RX
		keep_normal(gleft - 1, yoffset - line_height, EPAPER_WIDTH - 1, yoffset);

		// TX and RX: half height, one above the other; dashed = off, black = busy
		{
			const uint8_t bl = 100, br = 122;
			const uint8_t top_y = yoffset - line_height;
			const uint8_t mid = top_y + line_height / 2;
			const uint8_t *glyphs[2][2] = {{m_glyph_t, m_glyph_x}, {m_glyph_r, m_glyph_x}};
			const uint8_t tops[2] = {top_y, (uint8_t)(mid + 1)};
			const uint8_t bottoms[2] = {mid, yoffset};
			const bool busy[2] = {m_lora_tx_busy, m_lora_rx_busy};
			const bool active[2] = {m_tracker_active, m_lora_rx_active};

			for(uint8_t k = 0; k < 2; k++) {
				uint8_t fill = busy[k] ? EPAPER_COLOR_BLACK : EPAPER_COLOR_WHITE;
				uint8_t text = busy[k] ? EPAPER_COLOR_WHITE : EPAPER_COLOR_BLACK;
				uint8_t frame = text | (active[k] ? 0 : EPAPER_LINE_DRAWING_MODE_DASHED);

				epaper_fb_fill_rect(bl, tops[k], br, bottoms[k], fill);
				epaper_fb_draw_rect(bl, tops[k], br, bottoms[k], frame);
				// two capitals of 8 x 6 with one column between them, in the middle of the box
				// (inside 21 x 10 pixels: 2 pixels to the frame on every side)
				int16_t inner_w = br - bl - 1, inner_h = bottoms[k] - tops[k] - 1;
				int16_t tx = bl + 1 + (inner_w - 17) / 2;
				int16_t ty = tops[k] + 1 + (inner_h - 6) / 2;
				draw_glyph8x6(tx, ty, glyphs[k][0], text);
				draw_glyph8x6(tx + 9, ty, glyphs[k][1], text);
				keep_normal(bl, tops[k], br, bottoms[k]);
			}
		}

		// track recorder: a dot while a track is recorded, a square when not
		{
			const uint8_t rx = 128;
			const uint8_t ry = yoffset - line_height / 2;
			if(tracklog_is_recording()) {
				draw_ring(rx, ry, 0, 4);
			} else {
				epaper_fb_fill_rect(rx - 3, ry - 3, rx + 3, ry + 3, EPAPER_COLOR_BLACK);
			}
		}

		// the map symbol in use: walking, bicycle or car (the SmartBeaconing presets), else its code;
		// in the middle between the recorder mark (up to x 132) and the battery (from x 166)
		draw_symbol_icon((133 + 165) / 2, yoffset - line_height + line_height / 2);

		epaper_fb_move_to(0, yoffset + 2);
		epaper_fb_line_to(EPAPER_WIDTH, yoffset + 2, EPAPER_COLOR_BLACK | EPAPER_LINE_DRAWING_MODE_DASHED);

		yoffset += line_height + 3;
	}

	// menusystem overrides everything while it is active.
	if(menusystem_is_active()) {
		menusystem_render(yoffset);
	} else {
		epaper_fb_move_to(0, yoffset);

		switch(m_display_state)
		{
			case DISP_STATE_STARTUP:
#ifdef STARTUP_LOGO
				startup_logo_draw();
				epaper_fb_set_font(&din1451m10pt7b);
#else
				{
					// kick scooter (Yedoo Wolfer style), riding to the right, standing on the name of the squad
					const int16_t wy = 86; // height of the axles

					// wheels: dark tires, hubs and 12 spokes
					draw_ring( 58, wy, 17, 21);
					draw_ring(142, wy, 17, 21);
					for(uint8_t k = 0; k < 12; k++) {
						float ang = (15.0f + 30.0f * k) * (3.14159265f / 180.0f);
						float c = cosf(ang), sn = sinf(ang);
						int16_t x0 = (int16_t)(3.0f * c + (c >= 0.0f ? 0.5f : -0.5f));
						int16_t y0 = (int16_t)(3.0f * sn + (sn >= 0.0f ? 0.5f : -0.5f));
						int16_t x1 = (int16_t)(16.0f * c + (c >= 0.0f ? 0.5f : -0.5f));
						int16_t y1 = (int16_t)(16.0f * sn + (sn >= 0.0f ? 0.5f : -0.5f));
						epaper_fb_move_to( 58 + x0, wy + y0);
						epaper_fb_line_to( 58 + x1, wy + y1, EPAPER_COLOR_BLACK);
						epaper_fb_move_to(142 + x0, wy + y0);
						epaper_fb_line_to(142 + x1, wy + y1, EPAPER_COLOR_BLACK);
					}
					epaper_fb_fill_rect( 56, wy - 2,  60, wy + 2, EPAPER_COLOR_BLACK);
					epaper_fb_fill_rect(140, wy - 2, 144, wy + 2, EPAPER_COLOR_BLACK);

					// dark frame: rear stays, low deck, tube up to the head tube, fork, stem and handlebar
					thick_line( 58, wy,      85, wy +  8, 2);
					thick_line( 58, wy,      85, wy + 11, 2);
					epaper_fb_fill_rect( 84, wy + 7, 116, wy + 11, EPAPER_COLOR_BLACK);
					thick_line(115, wy +  9, 118, wy -  5, 3);
					thick_line(118, wy -  5, 121, wy - 17, 3);
					thick_line(121, wy - 17, 130, wy - 32, 3);
					thick_line(131, wy - 30, 127, wy - 43, 3);
					thick_line(142, wy,     131, wy - 30, 2);
					thick_line(128, wy - 42, 125, wy - 56, 2);
					thick_line(117, wy - 57, 133, wy - 56, 2);
					epaper_fb_fill_rect(115, wy - 59, 121, wy - 56, EPAPER_COLOR_BLACK);

					// the name of the squad: the tires end 1 px above the capitals
					epaper_fb_set_font(&din1451m10pt7b);
					const char *squad = "HulajDzikSquad";
					epaper_fb_move_to(100 - epaper_fb_calc_text_width(squad) / 2, wy + 35);
					epaper_fb_draw_string(squad, EPAPER_COLOR_BLACK);
				}
#endif

				{
					// author, then the version with the callsign of the fork in capitals, split like in Info:
					// "v1.2-SP9TKN" and the build "261205-1910" (one line was wider than the screen)
					char ver[sizeof(VERSION)];
					memcpy(ver, VERSION, sizeof(ver));
					char *cs = strstr(ver, "sp9tkn");
					const char *build = NULL;
					if(cs) {
						for(uint8_t i = 0; i < 6; i++) {
							cs[i] = (char)toupper((unsigned char)cs[i]);
						}
						if(cs[6] == '-') {
							cs[6] = '\0';
							build = cs + 7;
						}
					}
					epaper_fb_move_to(0, build ? 154 : 174);
					epaper_fb_draw_string("Lora-APRS by DL5TKL", EPAPER_COLOR_BLACK);
					epaper_fb_move_to(0, build ? 174 : 194);
					epaper_fb_draw_string(ver, EPAPER_COLOR_BLACK);
					if(build) {
						epaper_fb_move_to(0, 194);
						epaper_fb_draw_string(build, EPAPER_COLOR_BLACK);
					}
				}
				break;

			case DISP_STATE_PASSKEY:
				{
					const char *text = "BLE Security Request";
					uint8_t width = epaper_fb_calc_text_width(text);

					epaper_fb_move_to(EPAPER_WIDTH/2 - width/2, 50);
					epaper_fb_draw_string(text, EPAPER_COLOR_BLACK);

					text = "PassKey:";
					width = epaper_fb_calc_text_width(text);

					epaper_fb_move_to(EPAPER_WIDTH/2 - width/2, 80);
					epaper_fb_draw_string(text, EPAPER_COLOR_BLACK);

					memcpy(s, m_passkey, 6);
					s[6] = '\0';

					width = epaper_fb_calc_text_width(s);

					epaper_fb_move_to(EPAPER_WIDTH/2 - width/2, 80 + 2*line_height);
					epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);
				}
				break;

			case DISP_STATE_GPS:
				epaper_fb_draw_string("GNSS-Status:", EPAPER_COLOR_BLACK);

				yoffset += line_height;
				epaper_fb_move_to(0, yoffset);

				if(m_nmea_data.pos_valid) {
					format_float(tmp1, sizeof(tmp1), m_nmea_data.lat, 6);
					snprintf(s, sizeof(s), "Lat: %s", tmp1);

					epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

					epaper_fb_move_to(150, yoffset);
					epaper_fb_draw_string("Alt:", EPAPER_COLOR_BLACK);

					yoffset += line_height;
					epaper_fb_move_to(0, yoffset);

					format_float(tmp1, sizeof(tmp1), m_nmea_data.lon, 6);
					snprintf(s, sizeof(s), "Lon: %s", tmp1);

					epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

					epaper_fb_move_to(150, yoffset);
					format_altitude(s, sizeof(s), m_nmea_data.altitude, 0, false);
					epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);
				} else {
					epaper_fb_draw_string("No fix :-(", EPAPER_COLOR_BLACK);
				}

				yoffset += line_height + line_height/2;
				epaper_fb_move_to(0, yoffset);

				for(uint8_t i = 0; i < NMEA_NUM_FIX_INFO; i++) {
					nmea_fix_info_t *fix_info = &(m_nmea_data.fix_info[i]);

					if(fix_info->sys_id == NMEA_SYS_ID_INVALID) {
						continue;
					}

					// per system as in the status line: used / tracked / in view
					uint8_t tracked = 0, in_view = 0;
					if(fix_info->sys_id == NMEA_SYS_ID_GPS) {
						tracked = gps_sats_tracked;
						in_view = m_nmea_data.sat_info_count_gps;
					} else if(fix_info->sys_id == NMEA_SYS_ID_GLONASS) {
						tracked = glonass_sats_tracked;
						in_view = m_nmea_data.sat_info_count_glonass;
					} else if(fix_info->sys_id == NMEA_SYS_ID_BEIDOU) {
						tracked = beidou_sats_tracked;
						in_view = m_nmea_data.sat_info_count_beidou;
					}

					snprintf(s, sizeof(s), "%s: %s %d/%d/%d",
							nmea_sys_id_to_short_name(fix_info->sys_id),
							nmea_fix_type_to_string(fix_info->fix_type),
							fix_info->sats_used, tracked, in_view);

					epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

					yoffset += line_height;
					epaper_fb_move_to(0, yoffset);
				}

				format_float(tmp1, sizeof(tmp1), m_nmea_data.hdop, 1);
				format_float(tmp2, sizeof(tmp2), m_nmea_data.vdop, 1);
				format_float(tmp3, sizeof(tmp3), m_nmea_data.pdop, 1);

				snprintf(s, sizeof(s), "DOP H: %s V: %s P: %s",
						tmp1, tmp2, tmp3);

				epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

				yoffset += line_height;
				epaper_fb_move_to(0, yoffset);
				break;

			case DISP_STATE_TRACKER:
				if(!aprs_can_build_frame()) {
					epaper_fb_draw_string("Tracker blocked.", EPAPER_COLOR_BLACK);

					yoffset += line_height;
					epaper_fb_move_to(0, yoffset);

					epaper_fb_draw_string("Source call not set!", EPAPER_COLOR_BLACK);
					break;
				} else {
					snprintf(s, sizeof(s), "Tracker %s.",
							m_tracker_active ? "running" : "stopped");
				}

				epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

				yoffset += 5 * line_height/4;
				epaper_fb_move_to(0, yoffset);

				uint8_t altitude_yoffset = yoffset;

				if(m_nmea_data.pos_valid) {
					format_float(tmp1, sizeof(tmp1), m_nmea_data.lat, 6);
					snprintf(s, sizeof(s), "Lat: %s", tmp1);
					epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

					yoffset += line_height;
					epaper_fb_move_to(0, yoffset);

					format_float(tmp1, sizeof(tmp1), m_nmea_data.lon, 6);
					snprintf(s, sizeof(s), "Lon: %s", tmp1);
					epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

					yoffset += line_height;
					epaper_fb_move_to(0, yoffset);

					format_altitude(tmp1, sizeof(tmp1), m_nmea_data.altitude, 1, true);
					snprintf(s, sizeof(s), "Alt: %s", tmp1);
					epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

					altitude_yoffset = yoffset;
				} else {
					epaper_fb_draw_string("No fix :-(", EPAPER_COLOR_BLACK);
				}

				yoffset += line_height * 5 / 4;
				epaper_fb_move_to(0, yoffset);

				snprintf(s, sizeof(s), "TX count: %lu", tracker_get_tx_counter());

				epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

				yoffset += line_height;
				epaper_fb_move_to(0, yoffset);
				epaper_fb_draw_string(tracklog_is_recording() ? "Track: recording" : "Track: off", EPAPER_COLOR_BLACK);

				yoffset += line_height * 5 / 4;
				epaper_fb_move_to(0, yoffset);

				if(m_nmea_data.speed_heading_valid) {
					format_speed(s, sizeof(s), m_nmea_data.speed, 1);

					epaper_fb_move_to(EPAPER_WIDTH - epaper_fb_calc_text_width(s), altitude_yoffset);
					epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

					static const uint8_t r = 30;
					uint8_t center_x = EPAPER_WIDTH - r - 5;
					uint8_t center_y = line_height*2 + r - 5;

					draw_compass(m_nmea_data.heading,
							center_x, center_y, r, EPAPER_COLOR_BLACK);
				} else {
					epaper_fb_draw_string("No speed / heading info.", EPAPER_COLOR_BLACK);
				}
				break;

			case DISP_STATE_LORA_RX_OVERVIEW:
				yoffset -= line_height;

				for(uint8_t i = 0; i < APRS_RX_HISTORY_SIZE+1; i++) {
					yoffset += 2*line_height;

					uint8_t fg_color, bg_color;

					if(i == m_display_rx_index) {
						fg_color = EPAPER_COLOR_WHITE;
						bg_color = EPAPER_COLOR_BLACK;
					} else {
						fg_color = EPAPER_COLOR_BLACK;
						bg_color = EPAPER_COLOR_WHITE;
					}

					epaper_fb_fill_rect(0, yoffset - 2*line_height, EPAPER_WIDTH, yoffset, bg_color);

#define HISTORY_TEXT_BASE_OFFSET 6

					if(i < APRS_RX_HISTORY_SIZE) {
						// decoded entries
						const aprs_rx_history_entry_t *entry = &aprs_history->history[i];

						// skip entries that have reception time 0, i.e. are not set.
						if(entry->rx_timestamp == 0) {
							continue;
						}

						// source call
						epaper_fb_move_to(0, yoffset - line_height - HISTORY_TEXT_BASE_OFFSET);
						epaper_fb_draw_string(entry->decoded.source, fg_color);

						// time since reception
						uint32_t timedelta = unix_now - entry->rx_timestamp;

						format_timedelta(s, sizeof(s), timedelta);

						epaper_fb_move_to(0, yoffset - HISTORY_TEXT_BASE_OFFSET);
						epaper_fb_draw_string(s, fg_color);

						// calculate distance and course if we know our own position
						if(m_nmea_has_position) {
							float distance = great_circle_distance_m(
									m_nmea_data.lat, m_nmea_data.lon,
									entry->decoded.lat, entry->decoded.lon);

							float direction = direction_angle(
									m_nmea_data.lat, m_nmea_data.lon,
									entry->decoded.lat, entry->decoded.lon);

							format_distance_short(s, sizeof(s), distance);

							epaper_fb_move_to(60, yoffset - HISTORY_TEXT_BASE_OFFSET);
							epaper_fb_draw_string(s, fg_color);

							// draw a nice arrow for the course

							uint8_t center_x = EPAPER_WIDTH - 3*line_height/2;
							uint8_t center_y = yoffset - line_height;

							// precalculate rotation arguments
							float rot_cos = cosf(direction * 3.14159f / 180.0f);
							float rot_sin = sinf(direction * 3.14159f / 180.0f);

							// start point at bottom
							float point_x = 0.0f;
							float point_y = (line_height-2);

							float rpoint_x = point_x * rot_cos - point_y * rot_sin;
							float rpoint_y = point_x * rot_sin + point_y * rot_cos;

							epaper_fb_move_to(
									center_x + (int8_t)(rpoint_x + 0.5f),
									center_y + (int8_t)(rpoint_y + 0.5f));

							// tip at top
							point_x = 0.0f;
							point_y = -(line_height-2);

							float tip_x = point_x * rot_cos - point_y * rot_sin;
							float tip_y = point_x * rot_sin + point_y * rot_cos;

							epaper_fb_line_to(
									center_x + (int8_t)(tip_x + 0.5f),
									center_y + (int8_t)(tip_y + 0.5f),
									fg_color);

							// line to the left of the tip
							point_x = -6.0f;
							point_y = -(line_height-2) + 6.0f;

							rpoint_x = point_x * rot_cos - point_y * rot_sin;
							rpoint_y = point_x * rot_sin + point_y * rot_cos;

							epaper_fb_line_to(
									center_x + (int8_t)(rpoint_x + 0.5f),
									center_y + (int8_t)(rpoint_y + 0.5f),
									fg_color);

							// line to the right of the tip
							point_x = 6.0f;
							point_y = -(line_height-2) + 6.0f;

							rpoint_x = point_x * rot_cos - point_y * rot_sin;
							rpoint_y = point_x * rot_sin + point_y * rot_cos;

							// first move to the tip again
							epaper_fb_move_to(
									center_x + (int8_t)(tip_x + 0.5f),
									center_y + (int8_t)(tip_y + 0.5f));

							epaper_fb_line_to(
									center_x + (int8_t)(rpoint_x + 0.5f),
									center_y + (int8_t)(rpoint_y + 0.5f),
									fg_color);
						}

					} else {
						// failed packet time
						epaper_fb_move_to(0, yoffset - line_height - HISTORY_TEXT_BASE_OFFSET);

						if(m_last_undecodable_timestamp > 0) {
							uint32_t timedelta = unix_now - m_last_undecodable_timestamp;

							format_timedelta(tmp1, sizeof(tmp1), timedelta);

							snprintf(s, sizeof(s), "Last error: %s ago", tmp1);
							epaper_fb_draw_string(s, fg_color);
						} else {
							epaper_fb_draw_string("Last error: never", fg_color);
						}
					}
				}
				break;

			case DISP_STATE_LORA_PACKET_DETAIL:
				if(m_display_rx_index < APRS_RX_HISTORY_SIZE) {
					const aprs_rx_history_entry_t *entry = &aprs_history->history[m_display_rx_index];

					epaper_fb_draw_string(entry->decoded.source, EPAPER_COLOR_BLACK);

					yoffset += line_height;
					epaper_fb_move_to(0, yoffset);

					format_float(tmp1, sizeof(tmp1), entry->decoded.lat, 6);
					snprintf(s, sizeof(s), "Lat: %s", tmp1);
					epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

					yoffset += line_height;
					epaper_fb_move_to(0, yoffset);

					format_float(tmp1, sizeof(tmp1), entry->decoded.lon, 6);
					snprintf(s, sizeof(s), "Lon: %s", tmp1);
					epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

					yoffset += line_height;
					epaper_fb_move_to(0, yoffset);

					format_altitude(tmp1, sizeof(tmp1), entry->decoded.alt, 1, true);
					snprintf(s, sizeof(s), "Alt: %s", tmp1);
					epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

					uint8_t altitude_yoffset = yoffset; // store it for later use

					yoffset += 5 * line_height / 4;
					epaper_fb_move_to(0, yoffset);

					strncpy(s, entry->decoded.comment, sizeof(s));
					if(strlen(s) > 40) {
						s[38] = '\0';
						strcat(s, "...");
					}
					epaper_fb_draw_string_wrapped(s, EPAPER_COLOR_BLACK);

					yoffset = epaper_fb_get_cursor_pos_y();

					if(m_nmea_has_position) {
						float distance = great_circle_distance_m(
								m_nmea_data.lat, m_nmea_data.lon,
								entry->decoded.lat, entry->decoded.lon);

						float direction = direction_angle(
								m_nmea_data.lat, m_nmea_data.lon,
								entry->decoded.lat, entry->decoded.lon);

						format_float(tmp1, sizeof(tmp1), imperial() ? distance / M_PER_MI : distance / 1000.0f, 3);
						snprintf(s, sizeof(s), "%s %s", tmp1, imperial() ? "mi" : "km");

						uint8_t text_width = epaper_fb_calc_text_width(s);

						epaper_fb_move_to(EPAPER_WIDTH - text_width, altitude_yoffset);
						epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

						static const uint8_t r = 30;
						uint8_t center_x = EPAPER_WIDTH - r - 5;
						uint8_t center_y = line_height*2 + r - 5;

						draw_compass(direction,
								center_x, center_y, r, EPAPER_COLOR_BLACK);

						// own heading for comparison (dotted), only when moving: standing, the heading is noise
						if(m_nmea_data.speed_heading_valid && m_nmea_data.speed >= 1.0f) {
							draw_compass_arrow(m_nmea_data.heading,
									center_x, center_y, r, EPAPER_COLOR_BLACK | EPAPER_LINE_DRAWING_MODE_DOTTED);
						}
					}

					yoffset += 5 * line_height / 4;
					epaper_fb_move_to(0, yoffset);

					epaper_fb_draw_string("R: ", EPAPER_COLOR_BLACK);

					format_float(tmp1, sizeof(tmp1), entry->raw.rssi, 1);
					epaper_fb_draw_string(tmp1, EPAPER_COLOR_BLACK);
					epaper_fb_draw_string(" / ", EPAPER_COLOR_BLACK);

					format_float(tmp1, sizeof(tmp1), entry->raw.snr, 2);
					epaper_fb_draw_string(tmp1, EPAPER_COLOR_BLACK);
					epaper_fb_draw_string(" / ", EPAPER_COLOR_BLACK);

					format_float(tmp1, sizeof(tmp1), entry->raw.signalRssi, 1);
					epaper_fb_draw_string(tmp1, EPAPER_COLOR_BLACK);
				} else {
					/* show error message */
					epaper_fb_draw_string("Decoder Error:", EPAPER_COLOR_BLACK);

					yoffset += line_height;
					epaper_fb_move_to(0, yoffset);

					epaper_fb_draw_string_wrapped(aprs_get_parser_error(), EPAPER_COLOR_BLACK);

					yoffset = epaper_fb_get_cursor_pos_y() + line_height * 5 / 4;
					epaper_fb_move_to(0, yoffset);

					/* ... and raw message */
					epaper_fb_draw_data_wrapped(m_last_undecodable_data.data, m_last_undecodable_data.data_len, EPAPER_COLOR_BLACK);

					yoffset = epaper_fb_get_cursor_pos_y() + 5 * line_height / 4;
					epaper_fb_move_to(0, yoffset);

					epaper_fb_draw_string("R: ", EPAPER_COLOR_BLACK);

					format_float(tmp1, sizeof(tmp1), m_last_undecodable_data.rssi, 1);
					epaper_fb_draw_string(tmp1, EPAPER_COLOR_BLACK);
					epaper_fb_draw_string(" / ", EPAPER_COLOR_BLACK);

					format_float(tmp1, sizeof(tmp1), m_last_undecodable_data.snr, 2);
					epaper_fb_draw_string(tmp1, EPAPER_COLOR_BLACK);
					epaper_fb_draw_string(" / ", EPAPER_COLOR_BLACK);

					format_float(tmp1, sizeof(tmp1), m_last_undecodable_data.signalRssi, 1);
					epaper_fb_draw_string(tmp1, EPAPER_COLOR_BLACK);
				}
				break;

			case DISP_STATE_CLOCK_BME280:
				{
					// local time according to the configured time zone (UTC by default)
					struct tm utc;
					char tz_label[12];
					wall_clock_get_local(&utc, tz_label, sizeof(tz_label));

					if(bme280_is_present()) {
						yoffset = EPAPER_HEIGHT / 4;
					} else {
						yoffset = EPAPER_HEIGHT / 2;
					}

					snprintf(s, sizeof(s), "%02d:%02d %s", utc.tm_hour, utc.tm_min, tz_label);
					uint8_t textwidth = epaper_fb_calc_text_width(s);

					epaper_fb_move_to(EPAPER_WIDTH/2 - textwidth/2, yoffset);
					epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

					snprintf(s, sizeof(s), "%04d-%02d-%02d", utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday);
					textwidth = epaper_fb_calc_text_width(s);

					yoffset += line_height;

					epaper_fb_move_to(EPAPER_WIDTH/2 - textwidth/2, yoffset);
					epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

					if(bme280_is_present()) {
						yoffset += line_height/2;

						epaper_fb_move_to(0, yoffset);
						epaper_fb_line_to(EPAPER_WIDTH, yoffset, EPAPER_COLOR_BLACK | EPAPER_LINE_DRAWING_MODE_DASHED);

						yoffset += line_height;

						epaper_fb_move_to(0, yoffset);
						epaper_fb_draw_string(wx_calib_is_active() ? "Temperature*:" : "Temperature:", EPAPER_COLOR_BLACK);

						float t_disp = wx_calib_temperature();
						format_float(tmp1, sizeof(tmp1), imperial() ? t_disp * 1.8f + 32.0f : t_disp, 2);
						snprintf(s, sizeof(s), "%s %s", tmp1, imperial() ? "F" : "C");

						epaper_fb_move_to(EPAPER_WIDTH - epaper_fb_calc_text_width(s), yoffset);
						epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

						yoffset += line_height;

						epaper_fb_move_to(0, yoffset);
						epaper_fb_draw_string(wx_calib_is_active() ? "Humidity*:" : "Humidity:", EPAPER_COLOR_BLACK);

						format_float(tmp1, sizeof(tmp1), wx_calib_humidity(), 2);
						snprintf(s, sizeof(s), "%s %%", tmp1);

						epaper_fb_move_to(EPAPER_WIDTH - epaper_fb_calc_text_width(s), yoffset);
						epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

						yoffset += line_height;

						epaper_fb_move_to(0, yoffset);
						epaper_fb_draw_string(wx_calib_is_active() ? "Pressure*:" : "Pressure:", EPAPER_COLOR_BLACK);

						float p_disp = wx_calib_pressure();
						format_float(tmp1, sizeof(tmp1), imperial() ? p_disp * 0.0295300f : p_disp, 2);
						snprintf(s, sizeof(s), "%s %s", tmp1, imperial() ? "inHg" : "hPa");

						epaper_fb_move_to(EPAPER_WIDTH - epaper_fb_calc_text_width(s), yoffset);
						epaper_fb_draw_string(s, EPAPER_COLOR_BLACK);

						yoffset += line_height;
					}
				}
				break;

			case DISP_STATE_CIRCLES:
				draw_circles_screen(yoffset - line_height + 1);
				break;

			case DISP_STATE_MESSAGES:
				draw_messages_screen(yoffset - line_height + 1);
				break;

			case DISP_STATE_BOOTLOADER:
				{
					// stays on the e-paper while the bootloader runs
					static const char *const lines[] = {
						"Firmware update", "", "Copy the .uf2 file", "to the drive", "TECHOBOOT.", "",
						"Reset: back to the", "current firmware.",
					};
					uint8_t base = yoffset - line_height + 17;
					for(uint8_t i = 0; i < sizeof(lines) / sizeof(lines[0]); i++) {
						epaper_fb_move_to(0, base + 21 * i);
						epaper_fb_draw_string(lines[i], EPAPER_COLOR_BLACK);
					}
				}
				break;

			case DISP_STATE_CLEAR:
				// draw nothing at all
				break;

			case DISP_STATE_END:
				// this state should never be reached.
				epaper_fb_draw_string("BUG! Please report!", EPAPER_COLOR_BLACK);
				break;
		}
	}

	// inverted colors: the whole picture at once; a cleared screen (e.g. after shutdown) stays white
	if(m_inverted && m_display_state != DISP_STATE_CLEAR) {
		epaper_fb_invert();

		// TX, RX and the battery look as in the normal mode
		for(uint8_t i = 0; i < m_keep_normal_n; i++) {
			epaper_fb_invert_rect(m_keep_normal[i].l, m_keep_normal[i].t, m_keep_normal[i].r, m_keep_normal[i].b);
		}
	}

	epaper_update(full_update);
}


