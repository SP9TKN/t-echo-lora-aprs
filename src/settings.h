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

#ifndef SETTINGS_H
#define SETTINGS_H

/**@file
 *
 * @brief Settings subsystem.
 *
 * @details
 * This module implements a settings storage based on Nordic’s flash data
 * storage (FDS) library.
 */

#include <stdint.h>
#include <stddef.h>
#include <sdk_errors.h>

/**@brief Settings entry IDs that can be queried or set.
 */
typedef enum
{
	SETTINGS_ID_INVALID          = 0x0000, // do not use

	SETTINGS_ID_SOURCE_CALL      = 0x0001,
	SETTINGS_ID_SYMBOL_CODE      = 0x0002,
	SETTINGS_ID_COMMENT          = 0x0003,
	SETTINGS_ID_LORA_POWER       = 0x0004,
	SETTINGS_ID_APRS_FLAGS       = 0x0005,
	SETTINGS_ID_LAST_BLE_SYMBOL  = 0x0006,
	SETTINGS_ID_RF_FREQUENCY     = 0x0007,
	SETTINGS_ID_LORA_MOD_CONFIG  = 0x0008,
	SETTINGS_ID_WX_CALIB         = 0x0009, // BME280 correction table, see wx_calib.h
	SETTINGS_ID_TIMEZONE         = 0x000A, // local time zone for the clock display, see wall_clock.h
	SETTINGS_ID_COMMENT_INTERVAL = 0x000B, // uint8: 0 = automatic, n = comment in every n-th position frame
	SETTINGS_ID_CIRCLES          = 0x000C, // rings of the "Circles" screen, see stations.h
	SETTINGS_ID_UNITS            = 0x000D, // uint8: units on the display, 0 metric, 1 imperial (display.h)
	SETTINGS_ID_MESSAGES         = 0x000E, // newest APRS messages, see messages.h (internal, not accessible via BLE)
	SETTINGS_ID_BEACONING        = 0x000F, // when position and weather reports are sent, see beacon.h
	SETTINGS_ID_DISPLAY_INVERT   = 0x0010, // uint8: 1 = inverted colors on the display (white on black)
	SETTINGS_ID_BACKLIGHT        = 0x0011, // uint8: display light 0 = auto (3 s after a button), 1 = always on, 2 = off

	SETTINGS_NUM_IDS
} settings_id_t;

/**@brief Virtual (read-only, not stored) setting IDs on the BLE settings interface.
 *
 * SETTINGS_VIRTUAL_ID_WX_LIVE returns the latest BME280 readout (32 bytes):
 *   [0]     status: bit0 BME280 present, bit1 readout available,
 *                   bit2 correction active, bit3 tracker running
 *                   bit4 GNSS powered (the device heats itself)
 *   [1]     firmware capabilities, see SETTINGS_WX_LIVE_CAP_*
 *   [2..3]  uint16 warm-up level of the heating model, 0..10000 = 0..100 %
 *   [4..15]  float raw temperature [degC], raw humidity [%rH], raw pressure [hPa]
 *   [16..27] float corrected temperature, humidity, pressure
 *   [28..31] uint32 age of the readout [ms] (0xFFFFFFFF if none)
 *   [32]    more firmware capabilities, see SETTINGS_WX_LIVE_CAP2_* (missing in older firmware)
 */
#define SETTINGS_VIRTUAL_ID_WX_LIVE  0x20

/** Capability bits in byte 1 of the SETTINGS_VIRTUAL_ID_WX_LIVE response,
 *  so a configuration client can tell which settings this firmware knows. */
#define SETTINGS_WX_LIVE_CAP_TIMEZONE   0x01 // SETTINGS_ID_TIMEZONE is supported
#define SETTINGS_WX_LIVE_CAP_GNSS_KEEP  0x02 // APRS flag bit 10 restores "Keep GNSS powered"
#define SETTINGS_WX_LIVE_CAP_COMMENT    0x04 // SETTINGS_ID_COMMENT_INTERVAL is supported
#define SETTINGS_WX_LIVE_CAP_HEATING    0x08 // WX_CALIB_FLAG_HEATING and the warm-up time constant
#define SETTINGS_WX_LIVE_CAP_MESSAGES   0x10 // APRS messages (virtual IDs 0x21..0x23)
#define SETTINGS_WX_LIVE_CAP_CIRCLES    0x20 // SETTINGS_ID_CIRCLES and the "Circles" screen
#define SETTINGS_WX_LIVE_CAP_UNITS      0x40 // SETTINGS_ID_UNITS
#define SETTINGS_WX_LIVE_CAP_FIRMWARE   0x80 // firmware version and restart into the bootloader (0x24, 0x25)

/** Capability bits in byte 32 of the SETTINGS_VIRTUAL_ID_WX_LIVE response. */
#define SETTINGS_WX_LIVE_CAP2_BEACONING 0x01 // SETTINGS_ID_BEACONING
#define SETTINGS_WX_LIVE_CAP2_APPLY_NOW 0x02 // LoRa power, APRS flags and an empty comment take effect without a restart
#define SETTINGS_WX_LIVE_CAP2_BEACON_NOW 0x04 // SETTINGS_VIRTUAL_ID_BEACON_NOW
#define SETTINGS_WX_LIVE_CAP2_INVERT    0x08 // SETTINGS_ID_DISPLAY_INVERT
#define SETTINGS_WX_LIVE_CAP2_TRACK     0x10 // track log, SETTINGS_VIRTUAL_ID_TRACK and _TRACK_DATA
#define SETTINGS_WX_LIVE_CAP2_BACKLIGHT 0x20 // SETTINGS_ID_BACKLIGHT
#define SETTINGS_WX_LIVE_CAP2_HEARD     0x40 // SETTINGS_VIRTUAL_ID_HEARD

/**@brief APRS messages over the BLE settings interface.
 *
 * SETTINGS_VIRTUAL_ID_MESSAGES
 *   select (no data): summary, 8 bytes:
 *     [0] stored messages, [1] outgoing messages waiting for an ack,
 *     [2..5] uint32 change counter (changes on new messages and state changes),
 *     [6] bit0 receiver on, bit1 receiver switched on only for acks, bit2 own callsign set
 *     [7] reserved
 *   write [index] (0 = newest): one message:
 *     [0] stored messages, [1] index, [2..5] uint32 sequence number,
 *     [6] direction (0 in, 1 out), [7] state (messages_state_t), [8] transmissions,
 *     [9] bit0 time is UNIX time, [10..13] uint32 time,
 *     then peer, message number and text, each terminated by '\0'
 *
 * SETTINGS_VIRTUAL_ID_SEND_MESSAGE
 *   write "ADDRESSEE\0text": queue a message; answer uint32 sequence number,
 *   on error one byte: 1 addressee, 2 text, 3 no own callsign, 4 too many pending
 *
 * SETTINGS_VIRTUAL_ID_RECEIVER
 *   select: [0] receiver on; write [0|1]: switch the receiver off/on
 */
#define SETTINGS_VIRTUAL_ID_MESSAGES      0x21
#define SETTINGS_VIRTUAL_ID_SEND_MESSAGE  0x22
#define SETTINGS_VIRTUAL_ID_RECEIVER      0x23

/**@brief Firmware: SETTINGS_VIRTUAL_ID_VERSION select returns the version string
 * (as shown in Info); writing [0x57] to SETTINGS_VIRTUAL_ID_BOOTLOADER shows an
 * instruction on the display and restarts into the UF2 bootloader (TECHOBOOT drive). */
#define SETTINGS_VIRTUAL_ID_VERSION       0x24
#define SETTINGS_VIRTUAL_ID_BOOTLOADER    0x25

/**@brief Clock: write a UNIX time (uint32, little endian) to SETTINGS_VIRTUAL_ID_SET_TIME.
 * It is taken only while the T-Echo has no time from the GNSS yet (answer [1]:
 * taken, [0]: GNSS time kept). The web configurator sends it after connecting. */
#define SETTINGS_VIRTUAL_ID_SET_TIME      0x26

/**@brief Send the position now: write anything to SETTINGS_VIRTUAL_ID_BEACON_NOW. The tracker sends a
 * position report (and the weather report, if it is on) with the next GNSS fix, without waiting for the
 * interval. Answer [1] = the GNSS has a fix, it goes out now; [2] = waiting for a fix; an error while the
 * tracker is off.
 */
#define SETTINGS_VIRTUAL_ID_BEACON_NOW    0x27

/**@brief Track log (tracklog.h).
 *
 * SETTINGS_VIRTUAL_ID_TRACK
 *   select: the status (TRACKLOG_STATUS_LEN bytes, see tracklog.h)
 *   write [1] start a recording, [2] stop, [3] delete all tracks, [4, uint32 id]
 *   delete one track: answer the status (an error if the command failed, e.g.
 *   start with a full log or an unknown track)
 *
 * SETTINGS_VIRTUAL_ID_TRACK_LIST
 *   write [first]: answer [number of tracks, first, count n, n entries of
 *   TRACKLOG_INFO_LEN bytes] (oldest track first, at most 10 per answer)
 *
 * SETTINGS_VIRTUAL_ID_TRACK_DATA
 *   write [uint32 track id, uint32 index, optional max. records]: answer
 *   [uint32 track id, uint32 index, count n, n records of 16 bytes] starting
 *   with record `index` of that track (0 = its start marker); n = 0 at the
 *   end, an error for an unknown track. At most 14 records per answer.
 */
#define SETTINGS_VIRTUAL_ID_TRACK         0x28
#define SETTINGS_VIRTUAL_ID_TRACK_LIST    0x29
#define SETTINGS_VIRTUAL_ID_TRACK_DATA    0x2A

/**@brief Heard stations (stations.h): write [first]: answer [number of stations, first,
 * count n, n entries of 80 bytes], heard most recently first, at most 3 per answer.
 * Entry (little endian): call[10], uint32 UNIX time of the last frame (0 unknown),
 * uint32 seconds since then, uint16 frames, int8 RSSI [dBm], int8 SNR x 4,
 * int32 latitude and longitude [1e-7 degrees] (INT32_MIN: no position), int16
 * altitude [m] (INT16_MIN: unknown), symbol table and code, uint32 distance [m] and
 * uint16 bearing [degrees] from the own position (0xFFFFFFFF / 0xFFFF: unknown),
 * via[12], comment[28] (texts zero-padded). */
#define SETTINGS_VIRTUAL_ID_HEARD         0x2B

/**@brief Events sent via the callback function.
 */
typedef enum
{
	SETTINGS_EVT_INIT,
	SETTINGS_EVT_UPDATE_COMPLETE
} settings_evt_t;


typedef void (*settings_callback)(settings_evt_t evt, settings_id_t id);

/**@brief Initialize the Settings subsystem.
 *
 * @returns   The result code of the FDS subsystem initialization.
 */
ret_code_t settings_init(settings_callback callback);

/**@brief Query a setting.
 *
 * @note
 * The result length will always be a multiple of 4 because FDS operates only
 * in that granularity.
 *
 * @param[in] id           ID of the setting to read.
 * @param[in] data         Pointer to memory where the read data is written.
 * @param[inout] data_len  Upon call, the value shall be set to the buffer
 *                         size. Will be updated with the number of bytes
 *                         written to the buffer.
 * @retval NRF_ERROR_NO_MEM   If the provided data_len was too small for the
 *                            record. data_len will be set to the required
 *                            length if this happens.
 * @retval err_code        The result from the FDS operations.
 */
ret_code_t settings_query(settings_id_t id, uint8_t *data, size_t *data_len);

/**@brief Write or delete a setting.
 * @details
 * This is an asynchronous operation.
 *
 * Set the data_len to 0 to delete an existing record. Otherwise, the record is
 * update if it exists or created if not.
 *
 * @note
 * The data will be padded such that the length is a multiple of 4 because FDS
 * operates only in that granularity. Make sure you can find out where the data
 * actually ends when you read it back.
 *
 * @param[in] id        ID of the setting to update.
 * @param[in] data      Pointer to the data to write.
 * @param[in] data_len  Length of the data to write (0 = delete record).
 * @returns             The result from fds_record_write().
 */
ret_code_t settings_write(settings_id_t id, const uint8_t *data, size_t data_len);

#endif // SETTINGS_H

