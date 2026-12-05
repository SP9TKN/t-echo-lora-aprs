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
 * APRS text messages: receive messages addressed to this station (and
 * acknowledge them), send messages with retries until they are acknowledged.
 *
 * All stored messages are kept in a log in flash (msglog.c) and restored after
 * a restart. messages_serialize()/messages_restore() is the older format
 * (8 messages in one settings record); it is still read once to take over
 * the messages saved by earlier firmware.
 */

#ifndef MESSAGES_H
#define MESSAGES_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <sdk_errors.h>

#define MESSAGES_TEXT_MAX      67   // APRS limit for the message text
#define MESSAGES_CALL_MAX       9   // addressee field width
#define MESSAGES_NO_MAX         5   // message number length
#define MESSAGES_STORE        100   // stored messages, both directions (all kept in the flash log)
#define MESSAGES_MAX_PENDING    4   // outgoing messages waiting for an ack
#define MESSAGES_TX_TRIES       4   // transmissions per outgoing message
#define MESSAGES_SAVED          8   // newest messages kept in flash (survive a restart)

/** Maximum length of the data written by messages_serialize(). */
#define MESSAGES_SAVE_MAX_LEN   (2 + MESSAGES_SAVED * (6 + 3 + MESSAGES_CALL_MAX + MESSAGES_NO_MAX + MESSAGES_TEXT_MAX))

/** Time of a restored message that had no valid (UNIX) time. */
#define MESSAGES_TIME_UNKNOWN   0xFFFFFFFFu

typedef enum {
	MESSAGES_DIR_IN  = 0,
	MESSAGES_DIR_OUT = 1,
} messages_dir_t;

typedef enum {
	MESSAGES_STATE_RECEIVED = 0, // incoming message
	MESSAGES_STATE_PENDING  = 1, // outgoing, waiting for an ack
	MESSAGES_STATE_ACKED    = 2, // outgoing, acknowledged by the addressee
	MESSAGES_STATE_REJECTED = 3, // outgoing, rejected by the addressee
	MESSAGES_STATE_NO_ACK   = 4, // outgoing, no ack after all retries
} messages_state_t;

typedef struct {
	uint32_t seq;        /**< increasing number, unique per message */
	uint8_t  dir;        /**< messages_dir_t */
	uint8_t  state;      /**< messages_state_t */
	uint8_t  tries;      /**< transmissions so far (outgoing) */
	bool     time_valid; /**< time is UNIX time (else seconds since start) */
	uint32_t time;
	char     peer[MESSAGES_CALL_MAX + 1];  /**< sender (incoming) or addressee (outgoing) */
	char     msgno[MESSAGES_NO_MAX + 1];   /**< APRS message number, may be empty */
	char     text[MESSAGES_TEXT_MAX + 1];

	// internal
	uint64_t next_ms;    /**< outgoing: next transmission; incoming: ack time */
	uint64_t last_ack_ms;
	bool     ack_due;    /**< incoming: an ack still has to be transmitted */

	// flash log (msglog.c)
	bool     stored;       /**< a full record of this message is in the log */
	uint8_t  stored_page;  /**< log page of that record */
	uint8_t  stored_state; /**< state and tries in the newest record (messages_persist_state()) */
	uint8_t  stored_tries;
} message_t;

/** Interface to the rest of the firmware (replaceable in tests). */
typedef struct {
	/** Own callsign with SSID; empty string if not set. */
	void (*get_own_call)(char *buf, size_t buf_len);
	/** Build and transmit ":addressee:text{msgno" (msgno may be empty).
	 *  NRF_ERROR_BUSY = radio busy, try again later. */
	ret_code_t (*transmit)(const char *addressee, const char *text, const char *msgno);
	/** Current UNIX time; false if the clock is not set yet. */
	bool (*get_unix_time)(uint32_t *unix_time);
} messages_io_t;

/**@brief Initialize. The seed randomizes the first message number after a restart. */
void messages_init(const messages_io_t *io, uint32_t seed);

/**@brief Process a received LoRa frame (with the "<\xff\x01" header).
 * @returns true if a new message for us arrived (show it). */
bool messages_on_rx(const uint8_t *frame, size_t len, uint64_t now_ms);

/**@brief Queue a message for transmission.
 * @returns NRF_ERROR_INVALID_PARAM (addressee), NRF_ERROR_INVALID_DATA (text),
 *          NRF_ERROR_INVALID_STATE (no own callsign), NRF_ERROR_NO_MEM (too many pending). */
ret_code_t messages_send(const char *addressee, const char *text, uint64_t now_ms, uint32_t *p_seq);

/**@brief Transmit due messages and acks (at most one transmission per call).
 * Call about once per second.
 * @returns true if anything changed (for a display update). */
bool messages_loop(uint64_t now_ms);

/**@brief True while outgoing messages wait for an ack. */
bool messages_tx_pending(void);

/**@brief Number of stored messages. */
uint8_t messages_count(void);

/**@brief Message by index, 0 = newest. */
const message_t *messages_get(uint8_t index);

/**@brief Number of outgoing messages waiting for an ack. */
uint8_t messages_pending_count(void);

/**@brief Incremented on every change (new message, state change). */
uint32_t messages_change_count(void);

/**@brief Check an addressee (1..9 characters: A-Z, 0-9, '-'). */
bool messages_valid_call(const char *call);

/**@brief Check a message text (1..67 printable ASCII characters except | ~ {). */
bool messages_valid_text(const char *text);

/**@brief Serialize the newest messages (at most MESSAGES_SAVED) for the flash.
 * @details Format: version (1), count, then per message, oldest first:
 * flags (bit 0 direction, bit 1 time valid, bits 4..6 state), tries,
 * time (uint32, little endian), and length + characters of peer, msgno and
 * text. A message still waiting for an ack is saved as "no ack" (its retries
 * are not resumed after a restart), so the retries do not change the data.
 * @returns the number of bytes, 0 if buf_len < MESSAGES_SAVE_MAX_LEN. */
size_t messages_serialize(uint8_t *buf, size_t buf_len);

/**@brief Restore messages saved with messages_serialize(); call right after
 * messages_init(). Up to 3 trailing bytes (flash padding) are ignored.
 * @returns false if the data is invalid (then nothing is restored). */
bool messages_restore(const uint8_t *data, size_t len);

/**@brief State and tries as kept in the flash log: a message still waiting for
 * an ack is kept as "no ack" after all tries (its retries are not resumed after
 * a restart), so the retries do not need flash writes. */
void messages_persist_state(const message_t *m, uint8_t *p_state, uint8_t *p_tries);

/**@brief Oldest message whose current state is not in the flash log yet.
 * *p_full (may be NULL): a full record is needed, else a state update.
 * @returns NULL if everything is saved. */
const message_t *messages_next_unsaved(bool *p_full);

/**@brief A record of message `seq` with this state was written to log page `page`. */
void messages_mark_saved(uint32_t seq, bool full, uint8_t page, uint8_t state, uint8_t tries);

/**@brief Log page `page` is going to be erased: messages whose full record is
 * there are written again. */
void messages_log_page_erased(uint8_t page);

/**@brief The clock became valid: messages stored with "seconds since start"
 * get their real time (and are written to the flash log again).
 * @param unix_now    current UNIX time
 * @param uptime_now  current seconds since start (same base as messages_on_rx()/messages_send() now_ms / 1000) */
void messages_fix_times(uint32_t unix_now, uint32_t uptime_now);

/**@brief Replay of the flash log at startup, oldest record first (after
 * messages_init()). A message with a known seq is replaced, not added. */
void messages_load(const message_t *m, uint8_t page);
void messages_load_state(uint32_t seq, uint8_t state, uint8_t tries);

#endif // MESSAGES_H
