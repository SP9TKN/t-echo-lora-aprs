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

#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdbool.h>
#include <stdint.h>


typedef enum
{
	DISP_STATE_STARTUP,
	DISP_STATE_PASSKEY,
	DISP_STATE_GPS,
	DISP_STATE_TRACKER,
	DISP_STATE_LORA_RX_OVERVIEW,
	DISP_STATE_LORA_PACKET_DETAIL,
	DISP_STATE_CIRCLES,  // heard stations around the own position (right after the station details)
	DISP_STATE_CLOCK_BME280,
	DISP_STATE_MESSAGES, // APRS text messages
	DISP_STATE_BOOTLOADER, // shown before restarting into the UF2 bootloader (not in the cycle)
	DISP_STATE_CLEAR, // for shutdown mode

	DISP_STATE_END
} display_state_t;


void redraw_display(bool full_update);

/* Units on the display (SETTINGS_ID_UNITS); APRS packets are not affected. */
#define DISPLAY_UNITS_METRIC    0  // m, km, km/h, degC, hPa
#define DISPLAY_UNITS_IMPERIAL  1  // ft, mi, mph, degF, inHg

void display_set_units(uint8_t units);

/**@brief Inverted colors: white on black (every screen except the cleared one). */
void display_set_inverted(bool inverted);
bool display_is_inverted(void);
uint8_t display_get_units(void);

/**@brief Circles screen zoom: every call enlarges by 20 % up to 200 %, then back to 100 %. */
void display_circles_zoom_step(void);
uint8_t display_circles_zoom_percent(void);

/**@brief Messages screen: texts too long for their line scroll in steps; the firmware
 * advances the step while nothing is pressed. 0 = the beginning of every text. */
void display_messages_scroll_set(uint8_t step);
/**@brief After a redraw of the Messages screen: some text did not fit its line. */
bool display_messages_scroll_needed(void);
/**@brief After a redraw of the Messages screen: every long text shows its end. */
bool display_messages_scroll_at_end(void);

#endif // DISPLAY_H
