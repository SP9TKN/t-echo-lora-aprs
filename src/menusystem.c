#include <stddef.h>
#include <string.h>
#include <stdio.h>

#ifdef SDL_DISPLAY
	// we are compiling for the emulator
	#include "sdl_display.h"
#else
	#include "epaper.h"
#endif

#include "menusystem.h"
#include "aprs.h"
#include "bme280.h"
#include "settings.h"
#include "config.h"
#include "wall_clock.h"
#include "display.h"
#include "tracklog.h"


#define ENTRY_IDX_EXIT               0

enum main_entry_ids_t {
	MAIN_ENTRY_IDX_RX           = 1,
	MAIN_ENTRY_IDX_TRACKER      = 2,
	MAIN_ENTRY_IDX_TRACK        = 3,
	MAIN_ENTRY_IDX_GNSS_UTILS   = 4,
	MAIN_ENTRY_IDX_INFO         = 5,
	MAIN_ENTRY_IDX_SHUTDOWN     = 6,

	MAIN_ENTRY_COUNT
};

enum track_entry_ids_t {
	TRACK_ENTRY_IDX_RECORDING   = 1,
	TRACK_ENTRY_IDX_LIST        = 2,
	TRACK_ENTRY_IDX_MEMORY      = 3,
	TRACK_ENTRY_IDX_DELETE      = 4,

	TRACK_ENTRY_COUNT
};

enum symbol_select_entry_ids_t {
	SYMBOL_SELECT_ENTRY_IDX_JOGGER      = 1,
	SYMBOL_SELECT_ENTRY_IDX_BICYCLE     = 2,
	SYMBOL_SELECT_ENTRY_IDX_MOTORCYCLE  = 3,
	SYMBOL_SELECT_ENTRY_IDX_CAR         = 4,
	SYMBOL_SELECT_ENTRY_IDX_TRUCK       = 5,
	SYMBOL_SELECT_ENTRY_IDX_CUSTOM      = 6,

	SYMBOL_SELECT_ENTRY_COUNT
};

enum info_entry_ids_t {
	INFO_ENTRY_IDX_VERSION           = 1,
	INFO_ENTRY_IDX_BUILD             = 2,
	INFO_ENTRY_IDX_APRS_SOURCE       = 3,
	INFO_ENTRY_IDX_APRS_DEST         = 4,
	INFO_ENTRY_IDX_APRS_SYMBOL       = 5,
	INFO_ENTRY_IDX_RF_FREQ           = 6,
	INFO_ENTRY_IDX_MOD_PARAMS        = 7,

	INFO_ENTRY_COUNT
};

enum aprs_config_entry_ids_t {
	APRS_CONFIG_ENTRY_IDX_COMPRESSED        = 1,
	APRS_CONFIG_ENTRY_IDX_ALTITUDE          = 2,
	APRS_CONFIG_ENTRY_IDX_DAO               = 3,
	APRS_CONFIG_ENTRY_IDX_ADVANCED          = 4,
	APRS_CONFIG_ENTRY_IDX_APRS_SYMBOL       = 5,
	APRS_CONFIG_ENTRY_IDX_POWER             = 6,

	APRS_CONFIG_ENTRY_COUNT
};

enum aprs_config_adv_entry_ids_t {
	APRS_CONFIG_ADV_ENTRY_IDX_PACKET_ID         = 1,
	APRS_CONFIG_ADV_ENTRY_IDX_VBAT              = 2,
	APRS_CONFIG_ADV_ENTRY_IDX_WEATHER           = 3,
	APRS_CONFIG_ADV_ENTRY_IDX_STARTUP           = 4,
	APRS_CONFIG_ADV_ENTRY_IDX_DIGIPEATING       = 5,
	APRS_CONFIG_ADV_ENTRY_IDX_COMMENT           = 6,

	APRS_CONFIG_ADV_ENTRY_COUNT
};

/* Settings: short enough that nothing scrolls */
enum gnss_utils_config_entry_ids_t {
	GNSS_UTILS_ENTRY_IDX_APRS_CONFIG       = 1,
	GNSS_UTILS_ENTRY_IDX_DEVICE_CONFIG     = 2,
	GNSS_UTILS_ENTRY_IDX_LIGHT             = 3,

	GNSS_UTILS_ENTRY_COUNT
};

/* Settings > Device config */
enum device_config_entry_ids_t {
	DEVICE_CONFIG_ENTRY_IDX_KEEP_ACTIVE    = 1,
	DEVICE_CONFIG_ENTRY_IDX_COLD_RESTART   = 2,
	DEVICE_CONFIG_ENTRY_IDX_TIMEZONE       = 3,
	DEVICE_CONFIG_ENTRY_IDX_UNITS          = 4,
	DEVICE_CONFIG_ENTRY_IDX_BLUETOOTH      = 5,
	DEVICE_CONFIG_ENTRY_IDX_INVERT         = 6,

	DEVICE_CONFIG_ENTRY_COUNT
};

/* Settings > Light: the backlight of the display (SETTINGS_ID_BACKLIGHT) */
static const char *LIGHT_MODE_TEXT[3] = {"auto", "on", "off"};

#define POWER_SELECT_ENTRY_COUNT   (LORA_PWR_NUM_ENTRIES)

/* Time zones selectable in the GNSS utilities menu (any other zone can be set via BLE). */
static const struct {
	int16_t offset_min;
	uint8_t dst_rule;
} TZ_PRESETS[] = {
	{   0, WALL_CLOCK_DST_NONE }, // UTC
	{  60, WALL_CLOCK_DST_EU   }, // CET/CEST (Poland, automatic DST)
	{  60, WALL_CLOCK_DST_NONE }, // UTC+1
	{ 120, WALL_CLOCK_DST_NONE }, // UTC+2
};

#define TZ_PRESET_COUNT (sizeof(TZ_PRESETS) / sizeof(TZ_PRESETS[0]))

/* Comment intervals selectable in the menu (0 = automatic, any other value can be set via BLE). */
static const uint8_t COMMENT_EVERY_N_PRESETS[] = {1, 2, 5, 10};

#define COMMENT_EVERY_N_PRESET_COUNT (sizeof(COMMENT_EVERY_N_PRESETS) / sizeof(COMMENT_EVERY_N_PRESETS[0]))

static void format_comment_interval(uint8_t every_n, char *buf, size_t buf_size)
{
	if(every_n == 0) {
		snprintf(buf, buf_size, "auto");
	} else if(every_n == 1) {
		snprintf(buf, buf_size, "every frame");
	} else {
		const char *suffix = "th";
		if((every_n % 100) < 11 || (every_n % 100) > 13) {
			switch(every_n % 10) {
				case 1: suffix = "st"; break;
				case 2: suffix = "nd"; break;
				case 3: suffix = "rd"; break;
				default: break;
			}
		}
		snprintf(buf, buf_size, "every %u%s", (unsigned)every_n, suffix);
	}
}

typedef struct menuentry_s menuentry_t;
typedef struct menu_s menu_t;

typedef void (*menuentry_handler_t)(menu_t *menu, menuentry_t *entry);

struct menuentry_s
{
	menuentry_handler_t  handler;   /**< Function pointer to call when this entry is activated. */
	const char          *text;      /**< Entry text */
	char                 value[32]; /**< Entry value (rendered right-aligned) */
};

struct menu_s
{
	menu_t      *prev_menu;
	size_t       prev_selected_entry;

	menuentry_t *entries;
	size_t       n_entries;
};

static menusystem_callback_t m_callback;

static menu_t m_main_menu;
static menu_t m_power_select_menu;
static menu_t m_aprs_config_menu;
static menu_t m_aprs_config_adv_menu;
static menu_t m_symbol_select_menu;
static menu_t m_info_menu;
static menu_t m_gnss_utils_menu;
static menu_t m_device_config_menu;
static menu_t m_track_menu;
static menu_t m_tracklist_menu;

static menuentry_t m_main_entries[MAIN_ENTRY_COUNT];
static menuentry_t m_power_select_entries[POWER_SELECT_ENTRY_COUNT];
static menuentry_t m_aprs_config_entries[APRS_CONFIG_ENTRY_COUNT];
static menuentry_t m_aprs_config_adv_entries[APRS_CONFIG_ADV_ENTRY_COUNT];
static menuentry_t m_symbol_select_entries[SYMBOL_SELECT_ENTRY_COUNT];
static menuentry_t m_info_entries[INFO_ENTRY_COUNT];
static menuentry_t m_gnss_utils_entries[GNSS_UTILS_ENTRY_COUNT];
static menuentry_t m_device_config_entries[DEVICE_CONFIG_ENTRY_COUNT];
static menuentry_t m_track_entries[TRACK_ENTRY_COUNT];

static bool m_track_delete_armed = false; // "Delete all" pressed once: the next press deletes

// Track > Tracks: newest first, built from tracklog.c whenever the values are updated
static menuentry_t m_tracklist_entries[1 + TRACKLOG_MAX_TRACKS];
static char        m_tracklist_text[TRACKLOG_MAX_TRACKS][16];
static uint32_t    m_tracklist_id[TRACKLOG_MAX_TRACKS];
static size_t      m_tracklist_armed = 0;  // entry pressed once: the next press deletes that track (0: none)

static void menu_handler_tracklist(menu_t *menu, menuentry_t *entry);

static size_t  m_selected_entry;
static menu_t *m_active_menu;


// import some variables from main.c to make updating the menu easier
extern bool m_lora_rx_active;
extern bool m_tracker_active;
extern bool m_gnss_keep_active;
extern bool m_ble_enabled;
extern uint8_t m_backlight_mode;


static void enter_submenu(menu_t *menu, size_t initial_index)
{
	menu->prev_menu = m_active_menu;
	menu->prev_selected_entry = m_selected_entry;
	m_active_menu = menu;
	m_selected_entry = initial_index;
	m_callback(MENUSYSTEM_EVT_REDRAW_REQUIRED, NULL);
}


static void leave_submenu(void)
{
	m_selected_entry = m_active_menu->prev_selected_entry;
	m_active_menu = m_active_menu->prev_menu;

	m_callback(MENUSYSTEM_EVT_REDRAW_REQUIRED, NULL);
}


static void menusystem_update_values(void)
{
	// main menu
	menuentry_t *entry = &(m_main_menu.entries[MAIN_ENTRY_IDX_RX]);
	if(m_lora_rx_active) {
		strncpy(entry->value, "on", sizeof(entry->value));
	} else {
		strncpy(entry->value, "off", sizeof(entry->value));
	}

	entry = &(m_main_menu.entries[MAIN_ENTRY_IDX_TRACKER]);
	if(m_tracker_active) {
		strncpy(entry->value, "on", sizeof(entry->value));
	} else {
		strncpy(entry->value, "off", sizeof(entry->value));
	}

	entry = &(m_main_menu.entries[MAIN_ENTRY_IDX_TRACK]);
	strncpy(entry->value, tracklog_is_recording() ? "rec" : "", sizeof(entry->value));

	// track menu
	entry = &(m_track_menu.entries[TRACK_ENTRY_IDX_RECORDING]);
	if(tracklog_is_recording()) {
		strncpy(entry->value, "on", sizeof(entry->value));
	} else if(tracklog_is_full()) {
		strncpy(entry->value, "full", sizeof(entry->value));
	} else {
		strncpy(entry->value, "off", sizeof(entry->value));
	}

	entry = &(m_track_menu.entries[TRACK_ENTRY_IDX_LIST]);
	snprintf(entry->value, sizeof(entry->value), "%u", (unsigned)tracklog_track_count());

	entry = &(m_track_menu.entries[TRACK_ENTRY_IDX_MEMORY]);
	snprintf(entry->value, sizeof(entry->value), "%u %%", (unsigned)tracklog_used_percent());

	entry = &(m_track_menu.entries[TRACK_ENTRY_IDX_DELETE]);
	strncpy(entry->value, m_track_delete_armed ? "press again" : "", sizeof(entry->value));

	// list of the tracks: start (local time) and distance, newest first
	{
		uint8_t n = tracklog_track_count();
		bool imperial = (display_get_units() == DISPLAY_UNITS_IMPERIAL);

		for(uint8_t k = 0; k < n; k++) {
			tracklog_track_t t;
			menuentry_t *e = &m_tracklist_entries[1 + k];
			if(!tracklog_track_info((uint8_t)(n - 1 - k), &t)) {
				break;
			}

			m_tracklist_id[k] = t.id;
			if(t.t0 != 0) {
				struct tm tm;
				wall_clock_unix_to_local(t.t0, &tm, NULL, 0);
				snprintf(m_tracklist_text[k], sizeof(m_tracklist_text[k]), "%02u.%02u %02u:%02u",
						(unsigned)tm.tm_mday % 100u, (unsigned)(tm.tm_mon + 1) % 100u,
						(unsigned)tm.tm_hour % 100u, (unsigned)tm.tm_min % 100u);
			} else {
				snprintf(m_tracklist_text[k], sizeof(m_tracklist_text[k]), "Track %lu", (unsigned long)t.id);
			}
			e->handler = menu_handler_tracklist;
			e->text = m_tracklist_text[k];

			if(m_tracklist_armed == (size_t)(1 + k)) {
				strncpy(e->value, "press again", sizeof(e->value));
			} else {
				// tenths of a km or mile, without floating point formatting
				uint32_t tenths = imperial ? (t.dist_m * 10u + 804u) / 1609u : (t.dist_m + 50u) / 100u;
				snprintf(e->value, sizeof(e->value), "%s%lu.%lu %s", t.recording ? "rec " : "",
						(unsigned long)(tenths / 10u), (unsigned long)(tenths % 10u), imperial ? "mi" : "km");
			}
		}

		if(n == 0) {
			m_tracklist_entries[1].handler = menu_handler_tracklist;
			m_tracklist_entries[1].text = "No tracks";
			m_tracklist_entries[1].value[0] = '\0';
			m_tracklist_id[0] = 0;
		}
		m_tracklist_menu.n_entries = 1 + (n ? n : 1);

		if(m_active_menu == &m_tracklist_menu && m_selected_entry >= m_tracklist_menu.n_entries) {
			m_selected_entry = m_tracklist_menu.n_entries - 1;
		}
	}

	// aprs config menu
	uint32_t aprs_flags = aprs_get_config_flags();

	entry = &(m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_COMPRESSED]);
	if(aprs_flags & APRS_FLAG_COMPRESS_LOCATION) {
		strncpy(entry->value,  "on", sizeof(entry->value));
	} else {
		strncpy(entry->value,  "off", sizeof(entry->value));
	}

	entry = &(m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_ALTITUDE]);
	if(aprs_flags & APRS_FLAG_ADD_ALTITUDE) {
		strncpy(entry->value,  "on", sizeof(entry->value));
	} else {
		strncpy(entry->value,  "off", sizeof(entry->value));
	}

	entry = &(m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_DAO]);
	if(aprs_flags & APRS_FLAG_ADD_DAO) {
		strncpy(entry->value,  "on", sizeof(entry->value));
	} else {
		strncpy(entry->value,  "off", sizeof(entry->value));
	}

	entry = &(m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_APRS_SYMBOL]);
	aprs_get_icon(&(entry->value[0]), &(entry->value[1]));
	entry->value[2] = '\0';

	entry = &(m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_POWER]);
	strncpy(entry->value, lora_power_to_str(lora_get_power()), sizeof(entry->value));

	// APRS symbol select menu
	entry = &(m_symbol_select_menu.entries[SYMBOL_SELECT_ENTRY_IDX_CUSTOM]);

	size_t len = sizeof(entry->value)-1;
	ret_code_t err_code = settings_query(SETTINGS_ID_LAST_BLE_SYMBOL, (uint8_t*)entry->value, &len);
	if(err_code == NRF_SUCCESS) {
		entry->value[len] = '\0';
	} else {
		// settings cannot be read, use default symbol code
		entry->value[0] = APRS_SYMBOL_TABLE;
		entry->value[1] = APRS_SYMBOL_ICON;
		entry->value[2] = '\0';
	}

	// advanced APRS config menu
	entry = &(m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_PACKET_ID]);
	if(aprs_flags & APRS_FLAG_ADD_FRAME_COUNTER) {
		strncpy(entry->value,  "on", sizeof(entry->value));
	} else {
		strncpy(entry->value,  "off", sizeof(entry->value));
	}

	entry = &(m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_VBAT]);
	if(aprs_flags & APRS_FLAG_ADD_VBAT) {
		strncpy(entry->value,  "on", sizeof(entry->value));
	} else {
		strncpy(entry->value,  "off", sizeof(entry->value));
	}

	entry = &(m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_WEATHER]);
	if(!bme280_is_present()) {
		strncpy(entry->value,  "N/A", sizeof(entry->value));
	} else if(aprs_flags & APRS_FLAG_ADD_WEATHER) {
		strncpy(entry->value,  "on", sizeof(entry->value));
	} else {
		strncpy(entry->value,  "off", sizeof(entry->value));
	}

	entry = &(m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_STARTUP]);

	bool rx_on = aprs_flags & APRS_FLAG_STARTUP_RX_ON;
	bool tx_on = aprs_flags & APRS_FLAG_STARTUP_TX_ON;

	if(!rx_on && !tx_on) {
		strncpy(entry->value,  "RX+TX off", sizeof(entry->value));
	} else if(rx_on && !tx_on) {
		strncpy(entry->value,  "RX only", sizeof(entry->value));
	} else if(!rx_on && tx_on) {
		strncpy(entry->value,  "TX only", sizeof(entry->value));
	} else {
		strncpy(entry->value,  "RX+TX on", sizeof(entry->value));
	}

	entry = &(m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_DIGIPEATING]);

	bool use_digipeating = aprs_flags & APRS_FLAG_USE_DIGIPEATING;
	bool use_widen_n = aprs_flags & APRS_FLAG_USE_WIDEN_N;

	if(!use_digipeating) {
		strncpy(entry->value,  "off", sizeof(entry->value));
	} else {
		if(use_widen_n) {
			strncpy(entry->value,  "WIDEn-n", sizeof(entry->value));
		} else {
			strncpy(entry->value,  "Dest. Call", sizeof(entry->value));
		}
	}

	entry = &(m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_COMMENT]);
	format_comment_interval(aprs_get_comment_interval(), entry->value, sizeof(entry->value));

	// info menu
	entry = &(m_info_menu.entries[INFO_ENTRY_IDX_APRS_SOURCE]);
	aprs_get_source(entry->value, sizeof(entry->value));

	entry = &(m_info_menu.entries[INFO_ENTRY_IDX_APRS_DEST]);
	aprs_get_dest(entry->value, sizeof(entry->value));

	entry = &(m_info_menu.entries[INFO_ENTRY_IDX_APRS_SYMBOL]);
	strcpy(entry->value, m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_APRS_SYMBOL].value); // already filled, see above

	entry = &(m_info_menu.entries[INFO_ENTRY_IDX_RF_FREQ]);
	snprintf(entry->value, sizeof(entry->value), "%ld Hz", lora_get_rf_freq());

	entry = &(m_info_menu.entries[INFO_ENTRY_IDX_MOD_PARAMS]);
	snprintf(entry->value, sizeof(entry->value), "[%02x %02x %02x %02x]h",
			lora_get_spreading_factor(),
			lora_get_bandwidth(),
			lora_get_coding_rate(),
			lora_get_ldro());

	// settings menu
	entry = &(m_gnss_utils_menu.entries[GNSS_UTILS_ENTRY_IDX_LIGHT]);
	strncpy(entry->value, LIGHT_MODE_TEXT[m_backlight_mode < 3 ? m_backlight_mode : 0], sizeof(entry->value));

	// device config menu
	entry = &(m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_KEEP_ACTIVE]);
	if(m_gnss_keep_active) {
		strncpy(entry->value, "on", sizeof(entry->value));
	} else {
		strncpy(entry->value, "off", sizeof(entry->value));
	}

	{
		int16_t tz_offset_min;
		uint8_t tz_dst_rule;
		wall_clock_get_timezone(&tz_offset_min, &tz_dst_rule);

		entry = &(m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_TIMEZONE]);
		wall_clock_format_timezone(tz_offset_min, tz_dst_rule, entry->value, sizeof(entry->value));
	}

	entry = &(m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_UNITS]);
	strncpy(entry->value, (display_get_units() == DISPLAY_UNITS_IMPERIAL) ? "imperial" : "metric", sizeof(entry->value));

	entry = &(m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_BLUETOOTH]);
	strncpy(entry->value, m_ble_enabled ? "on" : "off", sizeof(entry->value));

	entry = &(m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_INVERT]);
	strncpy(entry->value, display_is_inverted() ? "on" : "off", sizeof(entry->value));

}


static void menu_handler_main(menu_t *menu, menuentry_t *entry)
{
	size_t entry_idx = entry - &(menu->entries[0]);

	switch(entry_idx) {
		case ENTRY_IDX_EXIT:
			m_active_menu = NULL;
			m_callback(MENUSYSTEM_EVT_EXIT_MENU, NULL);
			break;

		case MAIN_ENTRY_IDX_RX:
			if(m_lora_rx_active) {
				m_callback(MENUSYSTEM_EVT_RX_DISABLE, NULL);
			} else {
				m_callback(MENUSYSTEM_EVT_RX_ENABLE, NULL);
			}
			menusystem_update_values();
			break;

		case MAIN_ENTRY_IDX_TRACKER:
			if(m_tracker_active) {
				m_callback(MENUSYSTEM_EVT_TRACKER_DISABLE, NULL);
			} else {
				m_callback(MENUSYSTEM_EVT_TRACKER_ENABLE, NULL);
			}
			menusystem_update_values();
			break;

		case MAIN_ENTRY_IDX_TRACK:
			m_track_delete_armed = false;
			m_tracklist_armed = 0;
			menusystem_update_values();
			enter_submenu(&m_track_menu, 0);
			break;

		case MAIN_ENTRY_IDX_GNSS_UTILS:
			enter_submenu(&m_gnss_utils_menu, 0);
			break;

		case MAIN_ENTRY_IDX_INFO:
			enter_submenu(&m_info_menu, 0);
			break;

		case MAIN_ENTRY_IDX_SHUTDOWN:
			m_active_menu = NULL;
			m_callback(MENUSYSTEM_EVT_SHUTDOWN, NULL);
			break;

		default:
			m_selected_entry = 0;
			m_callback(MENUSYSTEM_EVT_REDRAW_REQUIRED, NULL);
			break;
	}
}


static void menu_handler_aprs_config(menu_t *menu, menuentry_t *entry)
{
	size_t entry_idx = entry - &(menu->entries[0]);

	bool flags_changed = false;

	switch(entry_idx) {
		case ENTRY_IDX_EXIT:
			leave_submenu();
			break;

		case APRS_CONFIG_ENTRY_IDX_COMPRESSED:
			aprs_toggle_config_flag(APRS_FLAG_COMPRESS_LOCATION);
			flags_changed = true;
			break;

		case APRS_CONFIG_ENTRY_IDX_DAO:
			aprs_toggle_config_flag(APRS_FLAG_ADD_DAO);
			flags_changed = true;
			break;

		case APRS_CONFIG_ENTRY_IDX_ALTITUDE:
			aprs_toggle_config_flag(APRS_FLAG_ADD_ALTITUDE);
			flags_changed = true;
			break;

		case APRS_CONFIG_ENTRY_IDX_ADVANCED:
			enter_submenu(&m_aprs_config_adv_menu, 0);
			break;

		case APRS_CONFIG_ENTRY_IDX_APRS_SYMBOL:
			enter_submenu(&m_symbol_select_menu, 0);
			break;

		case APRS_CONFIG_ENTRY_IDX_POWER:
			enter_submenu(&m_power_select_menu, lora_get_power());
			break;

		default:
			m_selected_entry = 0;
			m_callback(MENUSYSTEM_EVT_REDRAW_REQUIRED, NULL);
			break;
	}

	if(flags_changed) {
		menusystem_evt_data_t evt_data;

		evt_data.aprs_flags.flags = aprs_get_config_flags();
		m_callback(MENUSYSTEM_EVT_APRS_FLAGS_CHANGED, &evt_data);

		menusystem_update_values();
	}
}


static void menu_handler_aprs_config_adv(menu_t *menu, menuentry_t *entry)
{
	size_t entry_idx = entry - &(menu->entries[0]);

	bool flags_changed = false;

	switch(entry_idx) {
		case ENTRY_IDX_EXIT:
			leave_submenu();
			break;

		case APRS_CONFIG_ADV_ENTRY_IDX_PACKET_ID:
			aprs_toggle_config_flag(APRS_FLAG_ADD_FRAME_COUNTER);
			flags_changed = true;
			break;

		case APRS_CONFIG_ADV_ENTRY_IDX_VBAT:
			aprs_toggle_config_flag(APRS_FLAG_ADD_VBAT);
			flags_changed = true;
			break;

		case APRS_CONFIG_ADV_ENTRY_IDX_WEATHER:
			if(bme280_is_present()) {
				aprs_toggle_config_flag(APRS_FLAG_ADD_WEATHER);
				flags_changed = true;
			}
			break;

		case APRS_CONFIG_ADV_ENTRY_IDX_STARTUP:
			{
				uint32_t aprs_flags = aprs_get_config_flags();

				bool rx_on = aprs_flags & APRS_FLAG_STARTUP_RX_ON;
				bool tx_on = aprs_flags & APRS_FLAG_STARTUP_TX_ON;

				if((!rx_on && !tx_on) || (rx_on && tx_on)) {
					// both off -> rx only
					// both on -> tx only
					aprs_toggle_config_flag(APRS_FLAG_STARTUP_RX_ON);
				} else {
					// rx only -> both on
					// tx only -> both off
					aprs_toggle_config_flag(APRS_FLAG_STARTUP_TX_ON);
				}

				flags_changed = true;
			}
			break;

		case APRS_CONFIG_ADV_ENTRY_IDX_DIGIPEATING:
			{
				uint32_t aprs_flags = aprs_get_config_flags();

				bool use_digipeating = aprs_flags & APRS_FLAG_USE_DIGIPEATING;
				bool use_widen_n = aprs_flags & APRS_FLAG_USE_WIDEN_N;

				if(!use_digipeating) {
					// digipeating disabled -> enable with destination call
					aprs_enable_config_flag(APRS_FLAG_USE_DIGIPEATING);
					aprs_disable_config_flag(APRS_FLAG_USE_WIDEN_N);
				} else if(!use_widen_n) {
					// digipeating on + dest. call -> enable widen_n
					aprs_enable_config_flag(APRS_FLAG_USE_WIDEN_N);
				} else {
					// digipeating on + widen_n -> disable
					aprs_disable_config_flag(APRS_FLAG_USE_DIGIPEATING);
				}

				flags_changed = true;
			}
			break;

		case APRS_CONFIG_ADV_ENTRY_IDX_COMMENT:
			{
				// auto -> 1 -> 2 -> 5 -> 10 -> auto; a custom value continues with the next larger preset
				uint8_t current = aprs_get_comment_interval();
				uint8_t next = 0;

				for(size_t i = 0; i < COMMENT_EVERY_N_PRESET_COUNT; i++) {
					if(COMMENT_EVERY_N_PRESETS[i] > current) {
						next = COMMENT_EVERY_N_PRESETS[i];
						break;
					}
				}

				menusystem_evt_data_t evt_data;
				evt_data.comment_interval.every_n = next;
				m_callback(MENUSYSTEM_EVT_COMMENT_INTERVAL_CHANGED, &evt_data);
				menusystem_update_values();
			}
			break;

		default:
			m_selected_entry = 0;
			m_callback(MENUSYSTEM_EVT_REDRAW_REQUIRED, NULL);
			break;
	}

	if(flags_changed) {
		menusystem_evt_data_t evt_data;

		evt_data.aprs_flags.flags = aprs_get_config_flags();
		m_callback(MENUSYSTEM_EVT_APRS_FLAGS_CHANGED, &evt_data);

		menusystem_update_values();
	}
}


static void menu_handler_symbol_select(menu_t *menu, menuentry_t *entry)
{
	size_t entry_idx = entry - &(menu->entries[0]);

	menusystem_evt_data_t evt_data;

	switch(entry_idx) {
		case ENTRY_IDX_EXIT:
			leave_submenu();
			break;

		case SYMBOL_SELECT_ENTRY_IDX_JOGGER:
		case SYMBOL_SELECT_ENTRY_IDX_BICYCLE:
		case SYMBOL_SELECT_ENTRY_IDX_MOTORCYCLE:
		case SYMBOL_SELECT_ENTRY_IDX_CAR:
		case SYMBOL_SELECT_ENTRY_IDX_TRUCK:
		case SYMBOL_SELECT_ENTRY_IDX_CUSTOM:
			evt_data.aprs_symbol.table = entry->value[0];
			evt_data.aprs_symbol.symbol = entry->value[1];
			m_callback(MENUSYSTEM_EVT_APRS_SYMBOL_CHANGED, &evt_data);
			leave_submenu();
			menusystem_update_values();
			break;

		default:
			m_selected_entry = 0;
			m_callback(MENUSYSTEM_EVT_REDRAW_REQUIRED, NULL);
			break;
	}
}


static void menu_handler_power_select(menu_t *menu, menuentry_t *entry)
{
	size_t entry_idx = entry - &(menu->entries[0]);

	menusystem_evt_data_t evt_data;

	evt_data.lora_power.power = entry_idx;
	m_callback(MENUSYSTEM_EVT_LORA_POWER_CHANGED, &evt_data);
	leave_submenu();
	menusystem_update_values();
}


static void menu_handler_info(menu_t *menu, menuentry_t *entry)
{
	leave_submenu();
}


static void menu_handler_gnss_utils(menu_t *menu, menuentry_t *entry)
{
	size_t entry_idx = entry - &(menu->entries[0]);

	switch(entry_idx) {
		case ENTRY_IDX_EXIT:
			leave_submenu();
			break;

		case GNSS_UTILS_ENTRY_IDX_APRS_CONFIG:
			enter_submenu(&m_aprs_config_menu, 0);
			break;

		case GNSS_UTILS_ENTRY_IDX_DEVICE_CONFIG:
			enter_submenu(&m_device_config_menu, 0);
			break;

		case GNSS_UTILS_ENTRY_IDX_LIGHT:
			{
				// auto -> on -> off -> auto
				menusystem_evt_data_t evt_data;
				evt_data.backlight.mode = (uint8_t)((m_backlight_mode + 1) % 3);
				m_callback(MENUSYSTEM_EVT_BACKLIGHT_CHANGED, &evt_data);
				menusystem_update_values();
			}
			break;
	}
}


static void menu_handler_device_config(menu_t *menu, menuentry_t *entry)
{
	size_t entry_idx = entry - &(menu->entries[0]);

	switch(entry_idx) {
		case ENTRY_IDX_EXIT:
			leave_submenu();
			break;

		case DEVICE_CONFIG_ENTRY_IDX_KEEP_ACTIVE:
			if(m_gnss_keep_active) {
				m_callback(MENUSYSTEM_EVT_GNSS_WARMUP_DISABLE, NULL);
			} else {
				m_callback(MENUSYSTEM_EVT_GNSS_WARMUP_ENABLE, NULL);
			}
			menusystem_update_values();
			break;

		case DEVICE_CONFIG_ENTRY_IDX_COLD_RESTART:
			m_callback(MENUSYSTEM_EVT_GNSS_COLD_REBOOT, NULL);
			menusystem_update_values();
			break;

		case DEVICE_CONFIG_ENTRY_IDX_TIMEZONE:
			{
				int16_t offset_min;
				uint8_t dst_rule;
				wall_clock_get_timezone(&offset_min, &dst_rule);

				// cycle through the presets; a custom zone (set via BLE) continues with the first one
				size_t next = 0;
				for(size_t i = 0; i < TZ_PRESET_COUNT; i++) {
					if(TZ_PRESETS[i].offset_min == offset_min && TZ_PRESETS[i].dst_rule == dst_rule) {
						next = (i + 1) % TZ_PRESET_COUNT;
						break;
					}
				}

				menusystem_evt_data_t evt_data;
				evt_data.time_zone.offset_min = TZ_PRESETS[next].offset_min;
				evt_data.time_zone.dst_rule = TZ_PRESETS[next].dst_rule;
				m_callback(MENUSYSTEM_EVT_TIMEZONE_CHANGED, &evt_data);
				menusystem_update_values();
			}
			break;

		case DEVICE_CONFIG_ENTRY_IDX_UNITS:
			{
				menusystem_evt_data_t evt_data;
				evt_data.units.units = (display_get_units() == DISPLAY_UNITS_IMPERIAL)
					? DISPLAY_UNITS_METRIC : DISPLAY_UNITS_IMPERIAL;
				m_callback(MENUSYSTEM_EVT_UNITS_CHANGED, &evt_data);
				menusystem_update_values();
			}
			break;

		case DEVICE_CONFIG_ENTRY_IDX_BLUETOOTH:
			m_callback(m_ble_enabled ? MENUSYSTEM_EVT_BLE_DISABLE : MENUSYSTEM_EVT_BLE_ENABLE, NULL);
			menusystem_update_values();
			break;

		case DEVICE_CONFIG_ENTRY_IDX_INVERT:
			m_callback(display_is_inverted() ? MENUSYSTEM_EVT_INVERT_DISABLE : MENUSYSTEM_EVT_INVERT_ENABLE, NULL);
			menusystem_update_values();
			break;
	}
}


static void menu_handler_track(menu_t *menu, menuentry_t *entry)
{
	size_t entry_idx = entry - &(menu->entries[0]);

	switch(entry_idx) {
		case ENTRY_IDX_EXIT:
			m_track_delete_armed = false;
			leave_submenu();
			break;

		case TRACK_ENTRY_IDX_RECORDING:
			m_track_delete_armed = false;
			m_callback(tracklog_is_recording() ? MENUSYSTEM_EVT_TRACK_STOP : MENUSYSTEM_EVT_TRACK_START, NULL);
			menusystem_update_values();
			break;

		case TRACK_ENTRY_IDX_LIST:
			m_track_delete_armed = false;
			m_tracklist_armed = 0;
			menusystem_update_values();
			enter_submenu(&m_tracklist_menu, 0);
			break;

		case TRACK_ENTRY_IDX_DELETE:
			// deleting cannot be undone: the first press only asks
			if(m_track_delete_armed) {
				m_track_delete_armed = false;
				m_callback(MENUSYSTEM_EVT_TRACK_DELETE, NULL);
			} else {
				m_track_delete_armed = true;
				m_callback(MENUSYSTEM_EVT_REDRAW_REQUIRED, NULL);
			}
			menusystem_update_values();
			break;

		default:
			// "Memory used" only shows a value
			m_track_delete_armed = false;
			menusystem_update_values();
			m_callback(MENUSYSTEM_EVT_REDRAW_REQUIRED, NULL);
			break;
	}
}


/* Track > Tracks: pressing a track asks, pressing it again deletes it. */
static void menu_handler_tracklist(menu_t *menu, menuentry_t *entry)
{
	size_t entry_idx = entry - &(menu->entries[0]);

	if(entry_idx == ENTRY_IDX_EXIT) {
		m_tracklist_armed = 0;
		menusystem_update_values();
		leave_submenu();
		return;
	}

	uint32_t id = m_tracklist_id[entry_idx - 1];
	if(id == 0) {
		m_callback(MENUSYSTEM_EVT_REDRAW_REQUIRED, NULL); // "No tracks"
		return;
	}

	if(m_tracklist_armed == entry_idx) {
		menusystem_evt_data_t evt_data;
		evt_data.track.id = id;
		m_tracklist_armed = 0;
		m_callback(MENUSYSTEM_EVT_TRACK_DELETE_ONE, &evt_data);
	} else {
		m_tracklist_armed = entry_idx;
	}

	menusystem_update_values();
	m_callback(MENUSYSTEM_EVT_REDRAW_REQUIRED, NULL);
}


void menusystem_init(menusystem_callback_t callback)
{
	m_callback = callback;

	// prepare the main menu
	m_main_menu.n_entries = MAIN_ENTRY_COUNT;
	m_main_menu.entries = m_main_entries;

	m_main_menu.entries[ENTRY_IDX_EXIT].handler = menu_handler_main;
	m_main_menu.entries[ENTRY_IDX_EXIT].text = "<<< Exit";
	m_main_menu.entries[ENTRY_IDX_EXIT].value[0] = '\0';

	m_main_menu.entries[MAIN_ENTRY_IDX_RX].handler = menu_handler_main;
	m_main_menu.entries[MAIN_ENTRY_IDX_RX].text = "Receiver";
	m_main_menu.entries[MAIN_ENTRY_IDX_RX].value[0] = '\0';

	m_main_menu.entries[MAIN_ENTRY_IDX_TRACKER].handler = menu_handler_main;
	m_main_menu.entries[MAIN_ENTRY_IDX_TRACKER].text = "Tracker";
	m_main_menu.entries[MAIN_ENTRY_IDX_TRACKER].value[0] = '\0';

	m_main_menu.entries[MAIN_ENTRY_IDX_TRACK].handler = menu_handler_main;
	m_main_menu.entries[MAIN_ENTRY_IDX_TRACK].text = "Track >";
	m_main_menu.entries[MAIN_ENTRY_IDX_TRACK].value[0] = '\0';

	m_main_menu.entries[MAIN_ENTRY_IDX_GNSS_UTILS].handler = menu_handler_main;
	m_main_menu.entries[MAIN_ENTRY_IDX_GNSS_UTILS].text = "Settings >";
	m_main_menu.entries[MAIN_ENTRY_IDX_GNSS_UTILS].value[0] = '\0';

	m_main_menu.entries[MAIN_ENTRY_IDX_INFO].handler = menu_handler_main;
	m_main_menu.entries[MAIN_ENTRY_IDX_INFO].text = "Info >";
	m_main_menu.entries[MAIN_ENTRY_IDX_INFO].value[0] = '\0';

	m_main_menu.entries[MAIN_ENTRY_IDX_SHUTDOWN].handler = menu_handler_main;
	m_main_menu.entries[MAIN_ENTRY_IDX_SHUTDOWN].text = "Shutdown";
	m_main_menu.entries[MAIN_ENTRY_IDX_SHUTDOWN].value[0] = '\0';

	// prepare the power select menu
	m_power_select_menu.n_entries = POWER_SELECT_ENTRY_COUNT;
	m_power_select_menu.entries = m_power_select_entries;

	for(lora_pwr_t pwr = 0; pwr < LORA_PWR_NUM_ENTRIES; pwr++) {
		size_t menu_idx = pwr;

		m_power_select_menu.entries[menu_idx].handler = menu_handler_power_select;
		m_power_select_menu.entries[menu_idx].text = lora_power_to_str(pwr);
		m_power_select_menu.entries[menu_idx].value[0] = '\0';
	}

	// prepare the APRS config menu
	m_aprs_config_menu.n_entries = APRS_CONFIG_ENTRY_COUNT;
	m_aprs_config_menu.entries = m_aprs_config_entries;

	m_aprs_config_menu.entries[ENTRY_IDX_EXIT].handler = menu_handler_aprs_config;
	m_aprs_config_menu.entries[ENTRY_IDX_EXIT].text = "<<< Back";
	m_aprs_config_menu.entries[ENTRY_IDX_EXIT].value[0] = '\0';

	m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_COMPRESSED].handler = menu_handler_aprs_config;
	m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_COMPRESSED].text = "Compressed format";
	m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_COMPRESSED].value[0] = '\0';

	m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_ALTITUDE].handler = menu_handler_aprs_config;
	m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_ALTITUDE].text = "Altitude";
	m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_ALTITUDE].value[0] = '\0';

	m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_DAO].handler = menu_handler_aprs_config;
	m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_DAO].text = "DAO";
	m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_DAO].value[0] = '\0';

	m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_ADVANCED].handler = menu_handler_aprs_config;
	m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_ADVANCED].text = "Advanced >>>";
	m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_ADVANCED].value[0] = '\0';

	m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_APRS_SYMBOL].handler = menu_handler_aprs_config;
	m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_APRS_SYMBOL].text = "Symbol >>>";
	m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_APRS_SYMBOL].value[0] = '\0';

	m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_POWER].handler = menu_handler_aprs_config;
	m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_POWER].text = "TX Power >";
	m_aprs_config_menu.entries[APRS_CONFIG_ENTRY_IDX_POWER].value[0] = '\0';

	// prepare the APRS config menu
	m_aprs_config_adv_menu.n_entries = APRS_CONFIG_ADV_ENTRY_COUNT;
	m_aprs_config_adv_menu.entries = m_aprs_config_adv_entries;

	m_aprs_config_adv_menu.entries[ENTRY_IDX_EXIT].handler = menu_handler_aprs_config_adv;
	m_aprs_config_adv_menu.entries[ENTRY_IDX_EXIT].text = "<<< Back";
	m_aprs_config_adv_menu.entries[ENTRY_IDX_EXIT].value[0] = '\0';

	m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_PACKET_ID].handler = menu_handler_aprs_config_adv;
	m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_PACKET_ID].text = "Frame counter";
	m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_PACKET_ID].value[0] = '\0';

	m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_VBAT].handler = menu_handler_aprs_config_adv;
	m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_VBAT].text = "Battery voltage";
	m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_VBAT].value[0] = '\0';

	m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_WEATHER].handler = menu_handler_aprs_config_adv;
	m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_WEATHER].text = "Weather report";
	m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_WEATHER].value[0] = '\0';

	m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_STARTUP].handler = menu_handler_aprs_config_adv;
	m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_STARTUP].text = "Startup state";
	m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_STARTUP].value[0] = '\0';

	m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_DIGIPEATING].handler = menu_handler_aprs_config_adv;
	m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_DIGIPEATING].text = "Digipeating";
	m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_DIGIPEATING].value[0] = '\0';

	m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_COMMENT].handler = menu_handler_aprs_config_adv;
	m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_COMMENT].text = "Comment";
	m_aprs_config_adv_menu.entries[APRS_CONFIG_ADV_ENTRY_IDX_COMMENT].value[0] = '\0';

	// prepare the symbol select menu
	m_symbol_select_menu.n_entries = SYMBOL_SELECT_ENTRY_COUNT;
	m_symbol_select_menu.entries = m_symbol_select_entries;

	m_symbol_select_menu.entries[ENTRY_IDX_EXIT].handler = menu_handler_symbol_select;
	m_symbol_select_menu.entries[ENTRY_IDX_EXIT].text = "<<< Cancel";
	m_symbol_select_menu.entries[ENTRY_IDX_EXIT].value[0] = '\0';

	m_symbol_select_menu.entries[SYMBOL_SELECT_ENTRY_IDX_JOGGER].handler = menu_handler_symbol_select;
	m_symbol_select_menu.entries[SYMBOL_SELECT_ENTRY_IDX_JOGGER].text = "Jogger";
	strcpy(m_symbol_select_menu.entries[SYMBOL_SELECT_ENTRY_IDX_JOGGER].value, "/[");

	m_symbol_select_menu.entries[SYMBOL_SELECT_ENTRY_IDX_BICYCLE].handler = menu_handler_symbol_select;
	m_symbol_select_menu.entries[SYMBOL_SELECT_ENTRY_IDX_BICYCLE].text = "Bicycle";
	strcpy(m_symbol_select_menu.entries[SYMBOL_SELECT_ENTRY_IDX_BICYCLE].value, "/b");

	m_symbol_select_menu.entries[SYMBOL_SELECT_ENTRY_IDX_MOTORCYCLE].handler = menu_handler_symbol_select;
	m_symbol_select_menu.entries[SYMBOL_SELECT_ENTRY_IDX_MOTORCYCLE].text = "Motorcycle";
	strcpy(m_symbol_select_menu.entries[SYMBOL_SELECT_ENTRY_IDX_MOTORCYCLE].value, "/<");

	m_symbol_select_menu.entries[SYMBOL_SELECT_ENTRY_IDX_CAR].handler = menu_handler_symbol_select;
	m_symbol_select_menu.entries[SYMBOL_SELECT_ENTRY_IDX_CAR].text = "Car";
	strcpy(m_symbol_select_menu.entries[SYMBOL_SELECT_ENTRY_IDX_CAR].value, "/>");

	m_symbol_select_menu.entries[SYMBOL_SELECT_ENTRY_IDX_TRUCK].handler = menu_handler_symbol_select;
	m_symbol_select_menu.entries[SYMBOL_SELECT_ENTRY_IDX_TRUCK].text = "Truck";
	strcpy(m_symbol_select_menu.entries[SYMBOL_SELECT_ENTRY_IDX_TRUCK].value, "/k");

	m_symbol_select_menu.entries[SYMBOL_SELECT_ENTRY_IDX_CUSTOM].handler = menu_handler_symbol_select;
	m_symbol_select_menu.entries[SYMBOL_SELECT_ENTRY_IDX_CUSTOM].text = "Custom";
	m_symbol_select_menu.entries[SYMBOL_SELECT_ENTRY_IDX_CUSTOM].value[0] = '\0';

	// prepare the info menu
	m_info_menu.n_entries = INFO_ENTRY_COUNT;
	m_info_menu.entries = m_info_entries;

	m_info_menu.entries[ENTRY_IDX_EXIT].handler = menu_handler_info;
	m_info_menu.entries[ENTRY_IDX_EXIT].text = "<<< Back";
	m_info_menu.entries[ENTRY_IDX_EXIT].value[0] = '\0';

	m_info_menu.entries[INFO_ENTRY_IDX_VERSION].handler = menu_handler_info;
	m_info_menu.entries[INFO_ENTRY_IDX_VERSION].text = "FW";
	m_info_menu.entries[INFO_ENTRY_IDX_BUILD].handler = menu_handler_info;
	m_info_menu.entries[INFO_ENTRY_IDX_BUILD].text = "Build";
	{
		// "v1.2-sp9tkn-YYMMDD-HHMM" is too long for one line: the build stamp gets its own
		const char *v = VERSION;
		size_t n = strlen(v);
		bool stamp = (n > 12 && v[n - 5] == '-' && v[n - 12] == '-');
		for(size_t i = n - 11; stamp && i < n; i++) {
			if(i != n - 5 && (v[i] < '0' || v[i] > '9')) {
				stamp = false;
			}
		}

		if(stamp) {
			snprintf(m_info_menu.entries[INFO_ENTRY_IDX_VERSION].value, sizeof(m_info_menu.entries[0].value),
					"%.*s", (int)(n - 12), v);
			snprintf(m_info_menu.entries[INFO_ENTRY_IDX_BUILD].value, sizeof(m_info_menu.entries[0].value),
					"%s", v + n - 11);
		} else {
			snprintf(m_info_menu.entries[INFO_ENTRY_IDX_VERSION].value, sizeof(m_info_menu.entries[0].value), "%s", v);
			snprintf(m_info_menu.entries[INFO_ENTRY_IDX_BUILD].value, sizeof(m_info_menu.entries[0].value), "-");
		}
	}

	m_info_menu.entries[INFO_ENTRY_IDX_APRS_SOURCE].handler = menu_handler_info;
	m_info_menu.entries[INFO_ENTRY_IDX_APRS_SOURCE].text = "Source";
	m_info_menu.entries[INFO_ENTRY_IDX_APRS_SOURCE].value[0] = '\0';

	m_info_menu.entries[INFO_ENTRY_IDX_APRS_DEST].handler = menu_handler_info;
	m_info_menu.entries[INFO_ENTRY_IDX_APRS_DEST].text = "Destination";
	m_info_menu.entries[INFO_ENTRY_IDX_APRS_DEST].value[0] = '\0';

	m_info_menu.entries[INFO_ENTRY_IDX_APRS_SYMBOL].handler = menu_handler_info;
	m_info_menu.entries[INFO_ENTRY_IDX_APRS_SYMBOL].text = "Symbol";
	m_info_menu.entries[INFO_ENTRY_IDX_APRS_SYMBOL].value[0] = '\0';

	m_info_menu.entries[INFO_ENTRY_IDX_RF_FREQ].handler = menu_handler_info;
	m_info_menu.entries[INFO_ENTRY_IDX_RF_FREQ].text = "RF Freq.";
	m_info_menu.entries[INFO_ENTRY_IDX_RF_FREQ].value[0] = '\0';

	m_info_menu.entries[INFO_ENTRY_IDX_MOD_PARAMS].handler = menu_handler_info;
	m_info_menu.entries[INFO_ENTRY_IDX_MOD_PARAMS].text = "Mod.";
	m_info_menu.entries[INFO_ENTRY_IDX_MOD_PARAMS].value[0] = '\0';

	// prepare the GNSS utilities menu
	m_gnss_utils_menu.n_entries = GNSS_UTILS_ENTRY_COUNT;
	m_gnss_utils_menu.entries = m_gnss_utils_entries;

	m_gnss_utils_menu.entries[ENTRY_IDX_EXIT].handler = menu_handler_gnss_utils;
	m_gnss_utils_menu.entries[ENTRY_IDX_EXIT].text = "<<< Back";
	m_gnss_utils_menu.entries[ENTRY_IDX_EXIT].value[0] = '\0';

	m_gnss_utils_menu.entries[GNSS_UTILS_ENTRY_IDX_APRS_CONFIG].handler = menu_handler_gnss_utils;
	m_gnss_utils_menu.entries[GNSS_UTILS_ENTRY_IDX_APRS_CONFIG].text = "APRS Config >";
	m_gnss_utils_menu.entries[GNSS_UTILS_ENTRY_IDX_APRS_CONFIG].value[0] = '\0';

	m_gnss_utils_menu.entries[GNSS_UTILS_ENTRY_IDX_DEVICE_CONFIG].handler = menu_handler_gnss_utils;
	m_gnss_utils_menu.entries[GNSS_UTILS_ENTRY_IDX_DEVICE_CONFIG].text = "Device config >";
	m_gnss_utils_menu.entries[GNSS_UTILS_ENTRY_IDX_DEVICE_CONFIG].value[0] = '\0';

	m_gnss_utils_menu.entries[GNSS_UTILS_ENTRY_IDX_LIGHT].handler = menu_handler_gnss_utils;
	m_gnss_utils_menu.entries[GNSS_UTILS_ENTRY_IDX_LIGHT].text = "Light";
	m_gnss_utils_menu.entries[GNSS_UTILS_ENTRY_IDX_LIGHT].value[0] = '\0';

	// prepare the device config menu (Settings > Device config)
	m_device_config_menu.n_entries = DEVICE_CONFIG_ENTRY_COUNT;
	m_device_config_menu.entries = m_device_config_entries;

	m_device_config_menu.entries[ENTRY_IDX_EXIT].handler = menu_handler_device_config;
	m_device_config_menu.entries[ENTRY_IDX_EXIT].text = "<<< Back";
	m_device_config_menu.entries[ENTRY_IDX_EXIT].value[0] = '\0';

	m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_KEEP_ACTIVE].handler = menu_handler_device_config;
	m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_KEEP_ACTIVE].text = "Keep GNSS powered";
	m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_KEEP_ACTIVE].value[0] = '\0';

	m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_COLD_RESTART].handler = menu_handler_device_config;
	m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_COLD_RESTART].text = "Cold restart";
	m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_COLD_RESTART].value[0] = '\0';

	m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_TIMEZONE].handler = menu_handler_device_config;
	m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_TIMEZONE].text = "Time zone";
	m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_TIMEZONE].value[0] = '\0';

	m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_UNITS].handler = menu_handler_device_config;
	m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_UNITS].text = "Units";
	m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_UNITS].value[0] = '\0';

	m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_BLUETOOTH].handler = menu_handler_device_config;
	m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_BLUETOOTH].text = "Bluetooth";
	m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_BLUETOOTH].value[0] = '\0';

	m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_INVERT].handler = menu_handler_device_config;
	m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_INVERT].text = "Inverted";
	m_device_config_menu.entries[DEVICE_CONFIG_ENTRY_IDX_INVERT].value[0] = '\0';

	// prepare the track menu
	m_track_menu.n_entries = TRACK_ENTRY_COUNT;
	m_track_menu.entries = m_track_entries;

	m_track_menu.entries[ENTRY_IDX_EXIT].handler = menu_handler_track;
	m_track_menu.entries[ENTRY_IDX_EXIT].text = "<<< Back";
	m_track_menu.entries[ENTRY_IDX_EXIT].value[0] = '\0';

	m_track_menu.entries[TRACK_ENTRY_IDX_RECORDING].handler = menu_handler_track;
	m_track_menu.entries[TRACK_ENTRY_IDX_RECORDING].text = "Recording";
	m_track_menu.entries[TRACK_ENTRY_IDX_RECORDING].value[0] = '\0';

	m_track_menu.entries[TRACK_ENTRY_IDX_LIST].handler = menu_handler_track;
	m_track_menu.entries[TRACK_ENTRY_IDX_LIST].text = "Tracks >";
	m_track_menu.entries[TRACK_ENTRY_IDX_LIST].value[0] = '\0';

	m_track_menu.entries[TRACK_ENTRY_IDX_MEMORY].handler = menu_handler_track;
	m_track_menu.entries[TRACK_ENTRY_IDX_MEMORY].text = "Memory used";
	m_track_menu.entries[TRACK_ENTRY_IDX_MEMORY].value[0] = '\0';

	m_track_menu.entries[TRACK_ENTRY_IDX_DELETE].handler = menu_handler_track;
	m_track_menu.entries[TRACK_ENTRY_IDX_DELETE].text = "Delete all";
	m_track_menu.entries[TRACK_ENTRY_IDX_DELETE].value[0] = '\0';

	// the list of tracks (entries filled in by menusystem_update_values())
	m_tracklist_menu.n_entries = 2;
	m_tracklist_menu.entries = m_tracklist_entries;

	m_tracklist_menu.entries[ENTRY_IDX_EXIT].handler = menu_handler_tracklist;
	m_tracklist_menu.entries[ENTRY_IDX_EXIT].text = "<<< Back";
	m_tracklist_menu.entries[ENTRY_IDX_EXIT].value[0] = '\0';
	m_tracklist_menu.entries[1].handler = menu_handler_tracklist;
	m_tracklist_menu.entries[1].text = "No tracks";
	m_tracklist_menu.entries[1].value[0] = '\0';

	m_active_menu = NULL;
}


void menusystem_enter(void)
{
	m_selected_entry = ENTRY_IDX_EXIT;
	m_active_menu = &m_main_menu;

	menusystem_update_values();
}


void menusystem_input(menusystem_input_t input)
{
	if(!m_active_menu) {
		return;
	}

	switch(input) {
		case MENUSYSTEM_INPUT_NEXT:
			m_selected_entry++;
			if(m_selected_entry >= m_active_menu->n_entries) {
				m_selected_entry = 0;
			}
			if(m_track_delete_armed || m_tracklist_armed) {
				// moved away from a delete entry: the question is withdrawn
				m_track_delete_armed = false;
				m_tracklist_armed = 0;
				menusystem_update_values();
			}
			m_callback(MENUSYSTEM_EVT_REDRAW_REQUIRED, NULL);
			break;

		case MENUSYSTEM_INPUT_CONFIRM:
			m_active_menu->entries[m_selected_entry].handler(
					m_active_menu, &(m_active_menu->entries[m_selected_entry]));
			break;
	}
}


void menusystem_render(uint8_t first_line_base)
{
	uint8_t yoffset = first_line_base;
	uint8_t line_height = epaper_fb_get_line_height();

	if(!m_active_menu) {
		epaper_fb_move_to(0, yoffset);
		epaper_fb_draw_string("Error: menu inactive.", EPAPER_COLOR_BLACK);
		return;
	}

	// more entries than lines: scroll so that the selected entry is visible
	size_t max_lines = (size_t)(EPAPER_HEIGHT - first_line_base) / line_height + 1;
	size_t first = 0;
	if(m_active_menu->n_entries > max_lines && m_selected_entry >= max_lines) {
		first = m_selected_entry - max_lines + 1;
	}

	for(size_t i = first; i < m_active_menu->n_entries && i < first + max_lines; i++) {
		uint8_t fg_color, bg_color;

		if(i == m_selected_entry) {
			fg_color = EPAPER_COLOR_WHITE;
			bg_color = EPAPER_COLOR_BLACK;
		} else {
			fg_color = EPAPER_COLOR_BLACK;
			bg_color = EPAPER_COLOR_WHITE;
		}

		epaper_fb_fill_rect(0, yoffset - line_height, EPAPER_WIDTH, yoffset, bg_color);
		epaper_fb_move_to(0, yoffset-6);
		epaper_fb_draw_string(m_active_menu->entries[i].text, fg_color);

		uint8_t textwidth = epaper_fb_calc_text_width(m_active_menu->entries[i].value);
		epaper_fb_move_to(EPAPER_WIDTH - textwidth, yoffset-6);
		epaper_fb_draw_string(m_active_menu->entries[i].value, fg_color);

		yoffset += line_height;
	}
}


bool menusystem_is_active(void)
{
	return m_active_menu != NULL;
}


void menusystem_close(void)
{
	if(m_active_menu) {
		m_active_menu = NULL;
		m_callback(MENUSYSTEM_EVT_EXIT_MENU, NULL);
	}
}
