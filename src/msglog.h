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
 * Message log in flash: every stored APRS message (messages.c) survives a
 * restart.
 *
 * The log is a ring of MSGLOG_PAGES flash pages outside the settings storage.
 * Records are only appended: a new message adds one record with the whole
 * message, a final state (acked, rejected, no ack) adds a small state record.
 * When a page is full, the next page is erased and used; it holds the oldest
 * records, which belong to messages no longer among the newest MESSAGES_STORE
 * (each message takes at most 2 records, 128 bytes, and the other pages hold
 * more than MESSAGES_STORE messages). Should a stored message still have its
 * record there, it is written again.
 *
 * Record (little endian, word aligned):
 *   uint32  0x4D47 << 16 | type << 8 | payload length
 *   uint32  record sequence number (increasing, orders the pages)
 *   payload, padded to a multiple of 4 bytes
 *   uint32  CRC-32 of the header and the payload: a record cut off by a power
 *           loss is recognized and the rest of that page is not used
 *
 *   type 1, message: uint32 seq, flags (bit 0 direction, bit 1 time valid,
 *           bits 4..6 state), tries, uint32 time, and length + characters of
 *           peer, message number and text
 *   type 2, state:   uint32 seq, state, tries
 */

#ifndef MSGLOG_H
#define MSGLOG_H

#include <stdint.h>
#include <stdbool.h>
#include <sdk_errors.h>

#define MSGLOG_PAGE_SIZE   4096
#define MSGLOG_PAGES       8
#define MSGLOG_SIZE        (MSGLOG_PAGES * MSGLOG_PAGE_SIZE)

// Flash address: below it the application (the linker script ends the
// application area there), above it free flash, the settings and the bootloader.
#define MSGLOG_START       0xD8000

/** Access to the log area (replaceable for tests). */
typedef struct {
	const uint8_t *base;                                                   /**< log area, readable */
	ret_code_t (*write)(uint32_t offset, const void *data, uint32_t len);  /**< start a write; completion: msglog_done() */
	ret_code_t (*erase)(uint8_t page);                                     /**< start a page erase; completion: msglog_done() */
} msglog_flash_t;

/**@brief Read the log and restore the messages into messages.c (call after messages_init()). */
void msglog_init(const msglog_flash_t *flash);

/**@brief Write what is not in the log yet, one operation at a time. Call regularly (main loop). */
void msglog_process(void);

/**@brief Completion of the operation started by msglog_process() (may be called from an interrupt). */
void msglog_done(bool success);

/**@brief True if everything is in the log and no operation is running. */
bool msglog_idle(void);

#ifndef MSGLOG_HOST_TEST
/**@brief The flash backend (nrf_fstorage with the SoftDevice); init after the SoftDevice is enabled. */
ret_code_t msglog_flash_init(void);
extern const msglog_flash_t msglog_nrf_flash;
#endif

#endif // MSGLOG_H
