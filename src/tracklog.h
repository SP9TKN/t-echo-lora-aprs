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
 * Track log in flash: the routes travelled, recorded on request (menu Track,
 * or the web configurator), listed, deleted one by one or all together, and
 * downloaded over Bluetooth (the configurator saves them as GPX or KML).
 *
 * The log takes TRACKLOG_PAGES flash pages between the application and the
 * message log (msglog.h). Every track has pages of its own, so deleting a
 * track erases its pages and frees the memory. A page starts with a header
 * (track id, number of the page within the track), then up to
 * TRACKLOG_PAGE_RECS records of 16 bytes are appended. A recording that needs
 * a page while none is free ends: nothing is overwritten.
 *
 * Page header (16 bytes): uint32 TRACKLOG_MAGIC, uint32 track id (increasing),
 * uint16 page number within the track, uint16 TRACKLOG_VERSION, uint32 check
 * (~(magic ^ id ^ (number | version << 16))). Pages without a valid header
 * (never used, or garbage of other firmware) are erased before use. Deleting
 * a track erases its first page first: a track whose first page is missing
 * (a reset while it was deleted) is removed at the next start.
 *
 * Record (16 bytes, little endian):
 *   uint32  UNIX time [s]
 *   int32   latitude  [1e-7 degrees]
 *   int32   longitude [1e-7 degrees]
 *   int16   altitude  [m]
 *   uint8   flags (TRACKLOG_FLAG_*)
 *   uint8   CRC-8 (polynomial 0x07, start 0x00) of the 15 bytes before: a record
 *           cut off by a power loss is recognized and skipped
 * A marker (TRACKLOG_FLAG_MARK) has no position: it records the start or the
 * end of a recording (TRACKLOG_MARK_*) with its time (0 if the clock was not
 * set yet). The first record of a track is its start marker.
 *
 * Points: while recording, a GNSS fix is stored when TRACKLOG_INTERVAL_S have
 * passed and the position moved at least TRACKLOG_MIN_DIST_M since the last
 * stored point; nothing is stored while standing. The recording continues
 * after a reset (the last marker of the newest track is "start"); switching
 * the T-Echo off ends it.
 */

#ifndef TRACKLOG_H
#define TRACKLOG_H

#include <stdint.h>
#include <stdbool.h>
#include <sdk_errors.h>

#define TRACKLOG_PAGE_SIZE   4096
#define TRACKLOG_PAGES       64
#define TRACKLOG_SIZE        (TRACKLOG_PAGES * TRACKLOG_PAGE_SIZE)

// Flash address: the linker script ends the application here, the message
// log (MSGLOG_START) follows right after the track log.
#define TRACKLOG_START       0x98000

#define TRACKLOG_REC_LEN     16
#define TRACKLOG_PAGE_RECS   (TRACKLOG_PAGE_SIZE / TRACKLOG_REC_LEN - 1) // 255 records after the page header
#define TRACKLOG_CAPACITY    (TRACKLOG_PAGES * TRACKLOG_PAGE_RECS)        // records in all pages
#define TRACKLOG_MAX_TRACKS  TRACKLOG_PAGES                               // every track needs a page
#define TRACKLOG_MAGIC       0x324B5254u                                  // "TRK2"
#define TRACKLOG_VERSION     2

#define TRACKLOG_INTERVAL_S  2   // at most one point every 2 s
#define TRACKLOG_MIN_DIST_M  4   // and only after moving 4 m (nothing while standing)
#define TRACKLOG_GAP_S       60  // no fix for longer: the next point starts a new segment

#define TRACKLOG_FLAG_NEW_TRACK    0x01 // point: the first one after "start"
#define TRACKLOG_FLAG_NEW_SEGMENT  0x02 // point: the first one after a reset or a longer time without a fix
#define TRACKLOG_FLAG_MARK         0x80 // marker, no position: (flags & 0x03) is TRACKLOG_MARK_*
#define TRACKLOG_MARK_START        1
#define TRACKLOG_MARK_STOP         2

/** Bits in byte 0 of the status (tracklog_status()). */
#define TRACKLOG_ST_RECORDING  0x01
#define TRACKLOG_ST_DELETING   0x02 // pages are being erased
#define TRACKLOG_ST_FULL       0x04 // no room for another recording
#define TRACKLOG_ST_NO_FIX     0x08 // recording, but the GNSS has no fix now
#define TRACKLOG_ST_READY      0x10 // always set (the track log is available)

/** Status for the configuration client (TRACKLOG_STATUS_LEN bytes, little endian):
 *  [0] TRACKLOG_ST_* bits, [1] TRACKLOG_VERSION, [2..3] uint16 tracks,
 *  [4..5] uint16 pages in use, [6..7] uint16 pages in all, [8..11] uint32 points
 *  of all tracks, [12..15] uint32 time of the first point, [16..19] of the last
 *  one (0: none), [20] TRACKLOG_INTERVAL_S, [21] TRACKLOG_MIN_DIST_M,
 *  [22..23] reserved */
#define TRACKLOG_STATUS_LEN  24

/** One track in the list (tracklog_track_info()), also sent over Bluetooth
 *  (TRACKLOG_INFO_LEN bytes): uint32 id, uint32 time of the first point (the
 *  start marker if there is no point yet; 0 unknown), uint32 time of the last
 *  point, uint32 points, uint32 distance [m], uint16 pages, uint8 flags (bit 0:
 *  recording now), uint8 reserved. */
#define TRACKLOG_INFO_LEN    24

typedef struct {
	uint32_t id;
	uint32_t t0;
	uint32_t t1;
	uint32_t points;
	uint32_t dist_m;
	uint16_t pages;
	bool     recording;
} tracklog_track_t;

/** One GNSS readout for tracklog_fix(). */
typedef struct {
	bool     valid;   /**< position fix */
	uint32_t time;    /**< UNIX time [s]; 0: the clock is not set */
	float    lat;     /**< degrees */
	float    lon;     /**< degrees */
	float    alt;     /**< meters */
} tracklog_fix_t;

/** Access to the log area (replaceable for tests). */
typedef struct {
	const uint8_t *base;                                                   /**< log area, readable */
	ret_code_t (*write)(uint32_t offset, const void *data, uint32_t len);  /**< start a write; completion: tracklog_done() */
	ret_code_t (*erase)(uint8_t page);                                     /**< start a page erase; completion: tracklog_done() */
} tracklog_flash_t;

/**@brief Read the log; the recording continues if it was running before a reset. */
void tracklog_init(const tracklog_flash_t *flash);

/**@brief Start a recording (a new track).
 * @retval NRF_ERROR_NO_MEM  no free page (download and delete tracks first). */
ret_code_t tracklog_start(uint32_t now);

/**@brief End the recording. */
ret_code_t tracklog_stop(uint32_t now);

/**@brief Delete one track (ends its recording). Its pages are erased in the background.
 * @retval NRF_ERROR_NOT_FOUND  no track with this id. */
ret_code_t tracklog_delete_track(uint32_t id);

/**@brief Delete all tracks (ends a recording). */
ret_code_t tracklog_delete(void);

/**@brief A GNSS readout (each update): stored if the recording runs and the rules allow. */
void tracklog_fix(const tracklog_fix_t *fix);

/**@brief Start the next flash operation. Call regularly (main loop). */
void tracklog_process(void);

/**@brief Completion of the operation started by tracklog_process() (may be called from an interrupt). */
void tracklog_done(bool success);

/**@brief True if nothing waits to be written or erased and no operation is running. */
bool tracklog_idle(void);

bool tracklog_is_recording(void);

/**@brief Share of the pages in use, 0..100 %. */
uint8_t tracklog_used_percent(void);

/**@brief True if there is no room for another recording. */
bool tracklog_is_full(void);

/**@brief Number of tracks; tracklog_track_info(0) is the oldest. */
uint8_t tracklog_track_count(void);

/**@brief Track number `index` (0 = oldest). Returns false if there is none. */
bool tracklog_track_info(uint8_t index, tracklog_track_t *info);

/**@brief The same in the Bluetooth layout (TRACKLOG_INFO_LEN bytes). */
bool tracklog_track_info_bytes(uint8_t index, uint8_t *out);

/**@brief Fill the status (TRACKLOG_STATUS_LEN bytes, see above). */
void tracklog_status(uint8_t *out, bool fix_now);

/**@brief Copy up to max_records records of track `id`, starting with its record
 * `index` (0 = its start marker). Returns the number copied (0 at the end),
 * -1 if there is no such track. */
int tracklog_read(uint32_t id, uint32_t index, uint8_t *out, uint8_t max_records);

#ifndef TRACKLOG_HOST_TEST
/**@brief The flash backend (nrf_fstorage with the SoftDevice); init after the SoftDevice is enabled. */
ret_code_t tracklog_flash_init(void);
extern const tracklog_flash_t tracklog_nrf_flash;
#endif

#endif // TRACKLOG_H
