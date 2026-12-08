/*
 * Copyright (c) 2021-2022 Thomas Kolb <cfr34k-git@tkolb.de> (drawing functions)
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
 * Frame buffer for the screen renderer (test/screens).
 *
 * The drawing functions further below are taken unchanged from
 * test/display/sdl_display.c, which uses the same code as src/epaper.c. Only
 * the pixel output differs: a plain array instead of the e-paper or an SDL window.
 */

#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "epaper.h"
#include "fasttrigon.h"

typedef struct
{
	uint8_t x;
	uint8_t y;
} point_t;

static point_t m_cursor;
static const GFXfont *m_font;

uint8_t g_fb[EPAPER_HEIGHT][EPAPER_WIDTH]; // 1 = white, 0 = black

void epaper_fb_set_pixel(uint8_t x, uint8_t y, uint8_t color)
{
	if(x >= EPAPER_WIDTH || y >= EPAPER_HEIGHT) {
		return;
	}

	g_fb[y][x] = (color & EPAPER_COLOR_MASK) ? 1 : 0;
}

void epaper_fb_clear(uint8_t color)
{
	memset(g_fb, (color & EPAPER_COLOR_MASK) ? 1 : 0, sizeof(g_fb));
}


void epaper_fb_invert(void)
{
	for(int y = 0; y < EPAPER_HEIGHT; y++) {
		for(int x = 0; x < EPAPER_WIDTH; x++) {
			g_fb[y][x] ^= 1;
		}
	}
}


void epaper_fb_invert_rect(uint8_t left, uint8_t top, uint8_t right, uint8_t bottom)
{
	for(int y = top; y <= bottom && y < EPAPER_HEIGHT; y++) {
		for(int x = left; x <= right && x < EPAPER_WIDTH; x++) {
			g_fb[y][x] ^= 1;
		}
	}
}


void epaper_fb_move_to(uint8_t x, uint8_t y)
{
	m_cursor.x = x;
	m_cursor.y = y;
}


/* Line-drawing using the Bresenham algorithm. */
void epaper_fb_line_to(uint8_t xe, uint8_t ye, uint8_t color)
{
	static uint16_t pixcount = 0;

	bool flip_xy = false; // mirror on the 45°-axis
	bool neg_x = false; // line moves leftwards (to smaller x)
	bool neg_y = false; // line moves upwards (to smaller y)

	uint8_t xa = m_cursor.x;
	uint8_t ya = m_cursor.y;

	uint8_t x = 0;
	uint8_t y = 0;

	int16_t dx = (int16_t)xe - (int16_t)xa;
	int16_t dy = (int16_t)ye - (int16_t)ya;

	if(abs(dy) > abs(dx)) {
		dx = (int16_t)ye - (int16_t)ya;
		dy = (int16_t)xe - (int16_t)xa;
		flip_xy = true;
	}

	if(dx < 0) {
		neg_x = true;
		dx = -dx;
	}

	if(dy < 0) {
		neg_y = true;
		dy = -dy;
	}

	int16_t d    = 2*dy - dx;

	int16_t d_o  = 2*dy;
	int16_t d_no = 2*(dy - dx);

	uint8_t line_drawing_mode = color & EPAPER_LINE_DRAWING_MODE_MASK;

	while(x <= dx) {
		int16_t tx = neg_x ? -x : x;
		int16_t ty = neg_y ? -y : y;

		bool draw_pixel = true;

		if(line_drawing_mode == EPAPER_LINE_DRAWING_MODE_DASHED) {
			draw_pixel = (pixcount % 8) < 5;
		} else if(line_drawing_mode == EPAPER_LINE_DRAWING_MODE_DOTTED_LIGHT) {
			draw_pixel = (pixcount % 3) == 0;
		} else if(line_drawing_mode == EPAPER_LINE_DRAWING_MODE_DOTTED) {
			draw_pixel = (pixcount % 2) == 0;
		}

		if(draw_pixel) {
			if(flip_xy) {
				epaper_fb_set_pixel(xa + ty, ya + tx, color);
			} else {
				epaper_fb_set_pixel(xa + tx, ya + ty, color);
			}
		}

		x++;

		if(d <= 0) {
			d += d_o;
		} else {
			d += d_no;
			y++;
		}

		pixcount++;
	}

	m_cursor.x = xe;
	m_cursor.y = ye;
}


void epaper_fb_circle(uint8_t radius, uint8_t color)
{
	point_t m_center = m_cursor;

	uint32_t npoints = 3UL * radius;

	epaper_fb_move_to(m_center.x + radius, m_center.y);

	for(uint32_t i = 0; i < npoints; i++) {
		int32_t delta_x = radius * fasttrigon_cos(i * FASTTRIGON_LUT_SIZE / npoints) / FASTTRIGON_SCALE;
		int32_t delta_y = radius * fasttrigon_sin(i * FASTTRIGON_LUT_SIZE / npoints) / FASTTRIGON_SCALE;

		epaper_fb_line_to((int32_t)m_center.x + delta_x, (int32_t)m_center.y + delta_y, color);
	}

	m_cursor = m_center;
}

void epaper_fb_draw_rect(uint8_t left, uint8_t top, uint8_t right, uint8_t bottom, uint8_t color)
{
	epaper_fb_move_to(left, bottom);
	epaper_fb_line_to(right, bottom, color);
	epaper_fb_line_to(right, top, color);
	epaper_fb_line_to(left, top, color);
	epaper_fb_line_to(left, bottom, color);
}

void epaper_fb_fill_rect(uint8_t left, uint8_t top, uint8_t right, uint8_t bottom, uint8_t color)
{
	for(uint8_t x = left; x <= right; x++) {
		for(uint8_t y = top; y <= bottom; y++) {
			epaper_fb_set_pixel(x, y, color);
		}
	}
}

/* Font-drawing functions: These support drawing text from Adafruit GFX fonts.
 * Use the 'fontconvert' utility from Adafruit GFX to generate fonts:
 * https://github.com/adafruit/Adafruit-GFX-Library/tree/master/fontconvert
 */

void epaper_fb_set_font(const GFXfont *font)
{
	m_font = font;
}

static uint8_t m_text_scale = 1;

void epaper_fb_set_text_scale(uint8_t scale)
{
	m_text_scale = (scale >= 1 && scale <= 4) ? scale : 1;
}

ret_code_t epaper_fb_draw_char(uint8_t c, uint8_t color)
{
	if(!m_font) {
		return NRF_ERROR_INVALID_STATE;
	}

	if(c < m_font->first || c > m_font->last) {
		return NRF_ERROR_INVALID_PARAM;
	}

	GFXglyph *glyph = &m_font->glyph[c - m_font->first];
	uint8_t  *bitmap = m_font->bitmap + glyph->bitmapOffset;

	uint32_t bitidx = 0;
	uint8_t current_byte = 0;

	for(uint32_t y = 0; y < glyph->height; y++) {
		for(uint32_t x = 0; x < glyph->width; x++) {
			if((bitidx & 0x7) == 0) {
				current_byte = bitmap[bitidx / 8];
			}

			if(current_byte & 0x80) {
				// every font pixel as a block of m_text_scale x m_text_scale display pixels
				int32_t px = (int32_t)m_cursor.x + ((int32_t)glyph->xOffset + (int32_t)x) * m_text_scale;
				int32_t py = (int32_t)m_cursor.y + ((int32_t)glyph->yOffset + (int32_t)y) * m_text_scale;
				for(uint8_t dy = 0; dy < m_text_scale; dy++) {
					for(uint8_t dx = 0; dx < m_text_scale; dx++) {
						if(px + dx >= 0 && px + dx < EPAPER_WIDTH && py + dy >= 0 && py + dy < EPAPER_HEIGHT) {
							epaper_fb_set_pixel((uint8_t)(px + dx), (uint8_t)(py + dy), color);
						}
					}
				}
			}

			current_byte <<= 1;
			bitidx++;
		}
	}

	m_cursor.x += glyph->xAdvance * m_text_scale;

	return NRF_SUCCESS;
}


uint8_t epaper_fb_calc_text_width(const char *s)
{
	uint8_t total_width = 0;

	while(*s) {
		char c = *s;

		// replace non-printable characters
		if(c < m_font->first || c > m_font->last) {
			c = '?';
		}

		GFXglyph *glyph = &m_font->glyph[c - m_font->first];

		total_width += glyph->xAdvance * m_text_scale;

		s++;
	}

	return total_width;
}


ret_code_t epaper_fb_draw_string(const char *s, uint8_t color)
{
	while(*s) {
		ret_code_t err_code = epaper_fb_draw_char((uint8_t)*s, color);

		if(err_code == NRF_ERROR_INVALID_PARAM) {
			// this character is not in the font, draw replacement character
			VERIFY_SUCCESS(epaper_fb_draw_char('?', color));
		} else {
			VERIFY_SUCCESS(err_code);
		}

		s++;
	}

	return NRF_SUCCESS;
}

ret_code_t epaper_fb_draw_data_wrapped(const uint8_t *s, size_t len, uint8_t color)
{
	uint8_t start_pos_x = m_cursor.x;

	if(!m_font) {
		return NRF_ERROR_INVALID_STATE;
	}

	for(size_t i = 0; i < len; i++) {
		char c = s[i];

		uint8_t endpos = m_cursor.x;
		if(c >= m_font->first && c <= m_font->last) {
			endpos += m_font->glyph[c - m_font->first].width;
		}

		if(endpos >= EPAPER_WIDTH) {
			m_cursor.x = start_pos_x;
			m_cursor.y += m_font->yAdvance;
		}

		ret_code_t err_code = epaper_fb_draw_char((uint8_t)c, color);

		if(err_code == NRF_ERROR_INVALID_PARAM) {
			// this character is not in the font, draw replacement character
			VERIFY_SUCCESS(epaper_fb_draw_char('?', color));
		} else {
			VERIFY_SUCCESS(err_code);
		}
	}

	return NRF_SUCCESS;
}


ret_code_t epaper_fb_draw_string_wrapped(const char *s, uint8_t color)
{
	return epaper_fb_draw_data_wrapped((const uint8_t*)s, strlen(s), color);
}


uint8_t epaper_fb_get_line_height(void)
{
	if(m_font) {
		return m_font->yAdvance;
	} else {
		return 0;
	}
}

uint8_t epaper_fb_get_cursor_pos_x(void)
{
	return m_cursor.x;
}

uint8_t epaper_fb_get_cursor_pos_y(void)
{
	return m_cursor.y;
}
