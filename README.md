# T-Echo LoRa-APRS – SP9TKN fork

LoRa-APRS firmware for the LilyGO T-Echo, a fork of [cfr34k/t-echo-lora-aprs](https://github.com/cfr34k/t-echo-lora-aprs)
by Thomas Kolb (DL5TKL). With it the T-Echo is a low-power LoRa-APRS tracker and receiver, compatible with the
common [LoRa-APRS iGates](https://github.com/lora-aprs/LoRa_APRS_iGate). The fork adds a web configurator, APRS
text messages, a map of heard stations with your speed and heading, BeiDou, metric or imperial units, a
temperature-dependent calibration of the BME280 sensor, a local time zone, firmware updates from the configurator
and some fixes.

Polish version of this page: [README.pl.md](README.pl.md).

<img src="doc/photos/t-echo.jpg" width="420" alt="LilyGO T-Echo running this firmware">

**Web configurator: <https://sp9tkn.github.io/t-echo-lora-aprs/>** – settings, messages, heard stations, tracks,
sensor calibration and firmware updates over Bluetooth, directly in Chrome or Edge (Windows, Android, macOS,
Linux). Install it as an app and it also works offline. Demo mode with a simulated T-Echo:
<https://sp9tkn.github.io/t-echo-lora-aprs/#demo>.

## Features

From the original firmware:

- Very low power: only the modules in use are powered and the nRF52840 sleeps most of the time. With the standard
  800 mAh battery: more than 10 hours of tracking, several days of receiving, 1 to 4 months of standby reachable
  over Bluetooth (depending on the hardware variant).
- Tracker with smart beaconing (transmissions depend on the movement), transmit power up to +22 dBm.
- Receiver: decodes received packets and shows the callsign, position, distance and direction; packets it cannot
  decode are shown as text.
- APRS positions in the plain format (with altitude and `!DAO!` precision) or compressed (13 characters including
  altitude and symbol); all of them are also decoded.
- E-paper with partial refresh (0.3 s, no flicker) and a full refresh every hour against ghosting.
- *Keep GNSS powered* to get a good fix before the tracker transmits; Bluetooth secured by passkey pairing.

New in this fork:

- **Web configurator** ([docs/index.html](docs/index.html)): callsign, comment, symbol, LoRa radio with presets
  (Poland, Europe, United Kingdom), packet options, position reports (SmartBeaconing), comment interval, time zone,
  units, display light, Circles screen, track recording. Saves only what changed, reads it back to verify; everything takes effect at once (older
  firmware: the configurator says which settings need a reset). The explanations sit behind the **i** button of
  each card, so a phone screen shows only the settings. When the connection drops (e.g. the app was in the
  background), the configurator connects again by itself and keeps reading new messages; the *Messages* tab shows
  the messages already read at once. Works from the hosted page, as an
  installed app that also works offline (Android and PC), or as a single file attached to every release. The page
  loads nothing from other sites (the fonts come with it); only the Firmware tab asks GitHub for the latest release.
- **Stations heard** (configurator, tab *Heard*): the stations the T-Echo decoded since it was switched on (up
  to 24, newest first) with the time, the number of frames, RSSI and SNR of the last one, position, altitude,
  distance and direction, map symbol, path and comment; laid out for a phone, without sideways scrolling.
- **Firmware updates** in the configurator (tab *Firmware*): version on the T-Echo and the latest release, download
  of the UF2 file and restart of the T-Echo into the UF2 bootloader over Bluetooth, with step-by-step instructions.
  The T-Echo shows what to do while the TECHOBOOT drive is open.
- **APRS messages**: the T-Echo receives messages addressed to it and acknowledges them, and sends messages typed
  in the configurator (up to 4 transmissions until the addressee acknowledges; the receiver is switched on by
  itself while waiting). New screen **Messages**: 4 messages per page, the touch button pages through them, a
  scroll bar shows the position. A text longer than its line **scrolls by itself** 2 s after the last button
  press (three passes, then it stays at its start). The T-Echo keeps the **100 newest messages**, also after a reset or shutdown: each
  message is written once to a log in its own flash area (32 kB, apart from the settings), a final state adds a
  few bytes. A message received before the T-Echo knew the time gets the time of reception as soon as the clock
  is set (GNSS or configurator). A new message is shown at once, also when the menu is open. The configurator
  shows the newest 20 and older ones on request, and reads only what is new.
- **Track recording** (menu *Track* or the configurator, tab *Track*): start and stop, the **list of the tracks**
  (start, distance) and **deleting each track on its own** or all of them, the memory used. While recording, the
  GNSS stays on (also with the tracker off) and the T-Echo stores a point every 2 s while moving (after at least
  4 m), nothing while standing: about 16 000 points, about 9 hours on the move, in a flash area of their own
  (256 kB, apart from the settings and messages). Every track has pages of its own (255 points each), so deleting a
  track frees its memory; a full memory stops the recording. A reset does not end the recording, switching off
  does. On the T-Echo: *Track → Tracks* lists the tracks, newest first; pressing a track twice deletes it. The
  configurator lists the same tracks and saves each of them, or all in one file, as **GPX** (map apps and route
  planners, e.g. Mapy.cz) or **KML** (Google Earth; the layout of the T-Deck KML, so the T-Deck reads it too).
  Every point has its time (UTC), position and altitude, and the **speed and course** the configurator works out
  from the neighbouring points (GPX: Garmin TrackPointExtension v2; KML: data arrays shown by Google Earth under
  the elevation profile, read by the T-Deck).
  A reset or a longer time without a fix starts a new part of a track. The status line shows a dot while a track
  is recorded and a square when not; the Tracker screen says *Track: recording* or *off*. The main menu is now
  *Receiver, Tracker, Track, Settings, Info, Shutdown*; *APRS Config* moved into *Settings*.
- **Status line**: TX and RX one above the other (dashed = off, black = transmitting or receiving), the track
  recorder mark, the map symbol in use as a small picture (jogger, bicycle, motorcycle, car or truck – every
  symbol of the menu; Custom and other symbols as a map pin with their code) and the battery.
- **Screens change only when you press the button**: a newly heard station no longer switches to *Received
  packets* (a new message still opens *Messages*). Order: GNSS, Tracker, Received packets, Packet details,
  **Circles**, Clock and weather, Messages. On *Packet details* the solid needle points to the station; the dotted
  one is your own heading, shown only while you move (from 3.6 km/h).
- **GPS, GLONASS and BeiDou**: the GNSS module (Quectel L76K) now uses BeiDou as well – more satellites, a faster
  and steadier fix. The GNSS screen shows per system the satellites used, tracked and in view.
- **Circles screen**: your position in the middle, north up, up to 4 distance rings (default: one ring at 25 km,
  set in the configurator) and the stations heard in the last hour (age limit adjustable), each with its callsign;
  stations beyond the largest ring are drawn at the edge. Bottom left: your speed (the number above its unit);
  bottom right: your heading as an arrow and in degrees (shown above walking speed). **Zoom**: every press of the
  touch button enlarges the view by 20 %, up to 200 %, and the next press goes back to 100 %; the callsigns grow
  with the zoom. Refreshed every 15 s while the GNSS is on, earlier only when the heading changes by 15° or the
  speed by 3 km/h, at most every 10 s: every e-paper refresh costs energy. A newly heard station appears with the
  next refresh.
- **Metric or imperial units** (configurator or menu *Settings → Device config → Units*): altitude, speed, distances,
  temperature and pressure on all screens. APRS packets keep the units the APRS specification prescribes.
- **BME280 calibration**: a correction table (up to 16 points) indexed by the sensor temperature, for temperature,
  humidity and pressure. Humidity can be recalculated physically for the corrected temperature (dew point).
  Optional heating model: the temperature and humidity corrections only apply while the GNSS is powered and grow
  as the T-Echo warms up (first-order model with a configurable time constant); the pressure correction always
  applies. Corrected values are marked with `*` on the weather screen and used in the APRS weather report.
  The configurator shows the table stored on the T-Echo, the live sensor readings and helps to add measurement
  points.
- **Time zone** for the clock screen: UTC, CET/CEST with automatic EU daylight saving time or a fixed offset
  (menu *Settings → Device config → Time zone*); in the configurator any offset, with or without EU daylight saving time.
  APRS packets stay in UTC. Without a GNSS time yet, the T-Echo takes the time of the phone or PC when the
  configurator connects; GNSS time has priority.
- **Menu *Settings*** (formerly *GNSS Utilities*): *APRS Config >*, *Device config >* and *Light* – it fits on
  the screen. *Device config*: Keep GNSS powered, cold restart, time zone, units, **Bluetooth on/off** (off: the
  T-Echo cannot be found, saves some energy and stays off after a restart) and **inverted colors** (white on
  black, also in the configurator). Menus scroll when they have more entries than lines; *Info* shows the firmware
  and its build date on two lines.
- **Display light** (menu *Settings → Light* or the configurator): *auto* – on for 3 s after a button press, as
  before; *on* – always on (empties the battery noticeably faster); *off* – never.
- **Position reports**: standard rules (as before), **SmartBeaconing** (interval by speed, reports on turns,
  minimum distance, a report while standing still; presets for walking, bicycle and car after the CA2RXU tracker)
  or a fixed interval, and the weather report interval (configurator, *Settings → Position reports*). The map symbol
  selects the preset (person on foot, bicycle, car and other vehicles), also when it is changed on the T-Echo.
- **Comment interval**: automatic (as before), in every frame or in every n-th frame
  (menu *Settings → APRS Config → Advanced → Comment*).
- **Keep GNSS powered** is remembered after shutdown and reset; switched in the configurator, it applies at once.
- **TOCALL APZTKN** (the APRS destination that identifies the firmware), from the experimental range: *APLETK* is
  the original firmware's, which has no APRS messages, so the fork does not send it (at the request of its author).
- **Polish LoRa-APRS parameters**: updating from a build of the `settings_for_poland` branch (434.855 MHz, SF9,
  CR 4/7) keeps these modulation parameters instead of falling back to SF12.
- Fixes of the original firmware: flash garbage collection for the settings storage (settings could stop saving),
  a failed settings write no longer blocks all further writes, deleting a setting works, a new LoRa packet no
  longer overwrites the buffer of a transmission in progress.

## Screens

| | | | |
|:-:|:-:|:-:|:-:|
| <img src="doc/screenshots/rendered/01_startup.png" width="190"><br>Start screen | <img src="doc/screenshots/rendered/02_gnss_status.png" width="190"><br>GNSS status: GPS, GLONASS, **BeiDou** | <img src="doc/screenshots/rendered/03_tracker.png" width="190"><br>Tracker | <img src="doc/screenshots/rendered/04_rx_overview.png" width="190"><br>Received packets |
| <img src="doc/screenshots/rendered/05_rx_detail.png" width="190"><br>Packet details | <img src="doc/screenshots/rendered/06_clock_weather.png" width="190"><br>Clock (local time) and corrected weather | <img src="doc/screenshots/rendered/07_circles.png" width="190"><br>**Circles** | <img src="doc/screenshots/rendered/08_messages.png" width="190"><br>**Messages** with scroll bar |
| <img src="doc/screenshots/rendered/09_passkey.png" width="190"><br>Bluetooth pairing PIN | <img src="doc/screenshots/rendered/10_menu_main.png" width="190"><br>Main menu | <img src="doc/screenshots/rendered/11_menu_gnss.png" width="190"><br>**Settings**: APRS Config, Device config, **Light** | <img src="doc/screenshots/rendered/12_menu_aprs.png" width="190"><br>Settings → APRS Config |
| <img src="doc/screenshots/rendered/13_menu_aprs_advanced.png" width="190"><br>Advanced with **Comment** interval | <img src="doc/screenshots/rendered/14_menu_info.png" width="190"><br>Info: firmware and build | <img src="doc/screenshots/rendered/15_bootloader.png" width="190"><br>**Firmware update** | <img src="doc/screenshots/rendered/16_clock_weather_imperial.png" width="190"><br>Clock and weather, **imperial** |
| <img src="doc/screenshots/rendered/17_circles_imperial.png" width="190"><br>Circles, **imperial** | <img src="doc/screenshots/rendered/18_tracker_imperial.png" width="190"><br>Tracker, **imperial** | <img src="doc/screenshots/rendered/19_startup_inverted.png" width="190"><br>Start screen, **inverted colors** | <img src="doc/screenshots/rendered/20_circles_inverted.png" width="190"><br>Circles, **inverted colors** |
| <img src="doc/screenshots/rendered/21_menu_track.png" width="190"><br>**Track**: recording, tracks, memory | <img src="doc/screenshots/rendered/22_menu_tracks.png" width="190"><br>**Tracks**: newest first, press twice to delete | <img src="doc/screenshots/rendered/23_menu_device.png" width="190"><br>Settings → **Device config** | <img src="doc/screenshots/rendered/24_circles_zoom_140.png" width="190"><br>Circles **zoomed** to 140 % |
| <img src="doc/screenshots/rendered/25_circles_zoom_200.png" width="190"><br>Circles **zoomed** to 200 % | <img src="doc/screenshots/rendered/26_messages_scrolled.png" width="190"><br>Messages: a long text **scrolls** by itself | | |

The pictures are rendered by [test/screens](test/screens) from the firmware's own drawing code; callsigns and
positions are made up.

- Status line: GNSS satellites used / tracked / in view of all systems (dashed frame = GNSS off), TX and RX, the
  track recorder (dot = recording, square = not), the map symbol in use, the battery.
- GNSS status: per system the fix and the satellites used / tracked / in view.
- Messages: `>` sent, `<` received, then the time and the state (`2/4` = second transmission, `ok` =
  acknowledged, `rej` = rejected, `fail` = no answer). The bar on the right appears when there are more pages.
- Circles: hollow squares are stations beyond the largest ring.

## Buttons

The T-Echo has a touch button on the top, a push button at the bottom left and the reset button at the top left.

- **Touch button**: backlight for 3 seconds (light *auto*) and a refresh of the display. On *Received packets* it
  shows the next packet, on *Messages* the next page of older messages (after the last page the newest again), on
  *Circles* it zooms in by 20 % (after 200 % back to 100 %).
- **Bottom-left button**: short press = next screen, long press = menu. Only this button changes the screen.
- **Touch button held + bottom-left button**: receiver and tracker on/off in turn: off → receiver → receiver and
  tracker → tracker → off.
- **In the menu**: the touch button moves to the next item, the bottom-left button selects it (switches it, opens a
  submenu marked `>` or goes back with `<<<`). Changes apply immediately.

## Web configurator

| | | |
|:-:|:-:|:-:|
| <img src="doc/screenshots/web/web_settings.png" width="240"><br>Settings | <img src="doc/screenshots/web/web_messages.png" width="240"><br>Messages | <img src="doc/screenshots/web/web_heard.png" width="240"><br>**Heard** |
| <img src="doc/screenshots/web/web_track.png" width="240"><br>Track | <img src="doc/screenshots/web/web_calibration.png" width="240"><br>Sensor calibration | <img src="doc/screenshots/web/web_firmware.png" width="240"><br>Firmware |

1. **Pair once** (saving settings needs a paired connection; the T-Echo shows a 6-digit PIN):
   - Windows: *Settings → Bluetooth & devices → Add device → Bluetooth → "T-Echo …"* and enter the PIN.
   - Android: the phone asks for the PIN at the first settings read.
2. Open <https://sp9tkn.github.io/t-echo-lora-aprs/> in Chrome or Edge. On iPhone use the Bluefy browser.
3. Click **Connect to T-Echo**. A progress bar shows every step; all settings are read automatically.
4. **Offline:** install the page as an app – Android: Chrome menu ⋮ → *Install app*; PC: the install icon in the
   address bar; or the button under *Help → Offline use*. The installed app works without internet, Bluetooth
   included; only the Firmware tab needs internet. On a PC you can also open `t-echo-configurator.html` from the
   [release](https://github.com/SP9TKN/t-echo-lora-aprs/releases) straight from the disk. There is no APK on
   purpose: on a phone the installed page is the app (Chrome adds the icon and keeps it up to date).

## Installation

> [!IMPORTANT]
> Back up `CURRENT.UF2` from the TECHOBOOT drive before the first installation: you need it to go back to
> Meshtastic or SoftRF. Without a backup there is a more complex
> [recovery procedure](https://github.com/cfr34k/t-echo-lora-aprs/issues/30#issuecomment-3091227024).

1. Download the UF2 file from [Releases](https://github.com/SP9TKN/t-echo-lora-aprs/releases) or in the
   configurator, tab *Firmware*.
2. Start the bootloader: connect the T-Echo by USB-C and press reset twice quickly, or, once this firmware runs,
   use *Restart into bootloader* in the configurator. A drive *TECHOBOOT* appears.
3. Copy the file onto that drive:
   - `t-echo-lora-aprs-with-sd-….uf2` for the first installation, also coming from Meshtastic or SoftRF
     (includes SoftDevice S140 7.2.0),
   - `t-echo-lora-aprs-….uf2` for updates of this or the original firmware v1.x.
4. The T-Echo installs it and restarts. Settings, calibration, messages and tracks are kept: they live in flash
   areas that the bootloader does not touch.
5. After the first installation set your callsign (configurator); without it the T-Echo does not transmit.

## Additions to the Bluetooth settings interface

| ID | Content |
|---|---|
| `0x09` | BME280 correction table (format in [src/wx_calib.h](src/wx_calib.h)) |
| `0x0A` | time zone: int16 offset in minutes, uint8 DST rule (0 none, 1 EU) |
| `0x0B` | comment interval: 0 automatic, n = every n-th position frame |
| `0x0C` | Circles screen: number of rings, station age limit, ring radii in 0.1 km |
| `0x0D` | units on the display: 0 metric, 1 imperial |
| `0x0E` | messages saved by earlier firmware (internal: taken over once into the message log, then deleted) |
| `0x0F` | position reports: standard, SmartBeaconing or fixed interval, weather report interval (format in [src/beacon.h](src/beacon.h)) |
| `0x10` | inverted colors on the display: 0 normal, 1 white on black |
| `0x11` | display light: 0 auto (3 s after a button), 1 always on, 2 off |
| `0x20` (virtual) | live BME280 readout, firmware capabilities (bytes 1 and 32), warm-up level |
| `0x21` (virtual) | message list (select: summary, write index: one message, 0 = newest) |
| `0x22` (virtual) | send a message (`ADDRESSEE\0text`) |
| `0x23` (virtual) | receiver on/off |
| `0x24` (virtual) | firmware version (select) |
| `0x25` (virtual) | write `0x57`: restart into the UF2 bootloader |
| `0x26` (virtual) | write a UNIX time (uint32): taken while the T-Echo has no GNSS time (answer 1 = taken) |
| `0x27` (virtual) | write anything: send the position (and the weather report, if on) at once or with the next fix (answer 1 = now, 2 = waiting for a fix); error while the tracker is off |
| `0x28` (virtual) | track log: select = status (24 bytes, see [src/tracklog.h](src/tracklog.h)); write 1 start, 2 stop, 3 delete all, 4 + uint32 id delete one track; answer the status |
| `0x29` (virtual) | list of the tracks: write the first index: answer the number of tracks, first index, count n and n entries of 24 bytes (id, first and last time, points, distance, pages, recording) |
| `0x2A` (virtual) | track data: write uint32 track id, uint32 index (and the maximum count): answer id, index, count n and n records of 16 bytes (time, position, altitude, flags); n = 0 at the end |
| `0x2B` (virtual) | stations heard: write the first index: answer the number of stations, first index, count n (up to 3) and n entries of 80 bytes (callsign, time, age, frames, RSSI, SNR, position, altitude, symbol, distance, direction, path, comment; layout in [src/settings.h](src/settings.h)) |

Details are in [src/settings.h](src/settings.h); the original interface is described in the
[manual of the original project](https://github.com/cfr34k/t-echo-lora-aprs/blob/main/doc/manual.adoc).

## Building

- Windows: `powershell -ExecutionPolicy Bypass -File build_win.ps1 -Clean` (needs xPack arm-none-eabi-gcc 9.3.1,
  MSYS2 make and Python; see the comments in the script). Newer GCC versions fail on warnings in the nRF5 SDK.
- Linux or macOS: `GNU_INSTALL_ROOT=<xPack arm-none-eabi-gcc 9.3.1>/bin/ tools/build_release.sh` (same output as
  the Windows script). `make` alone builds the ELF and HEX files for flashing over SWD.
- Tests: `make -C test/host` – messages, the message and track logs in flash (simulated, with power losses, failed
  writes and full memory), position reports, calibration and heating model, time zones (checked against the IANA database) and the calibration math of the
  configurator (needs a C compiler, Python 3 and Node.js).
- Screen pictures: `cd test/screens && make && mkdir -p out/raw && ./render_screens out` (needs zlib).

## Hardware and disclaimer

Supported: nRF52840, e-paper GDEH0154D67 (controller SSD1681), GNSS module L76K, LoRa transceiver SX1262. As the
original author warns, the firmware may not work on, or even damage, a T-Echo of a different hardware variant
(different pins, power supply or modules): compare `config/pinout.h` with your device. Use it at your own risk.

## Frequently asked questions

**How do I go back to another or the original firmware?** Flash your backup `CURRENT.UF2` first: it restores the
flash as delivered. Without a backup you can try the one the original author made from his device
([comment](https://github.com/cfr34k/t-echo-lora-aprs/issues/7#issuecomment-1387688548)), without guarantee. If the
T-Echo still does not start, the bootloader can be flashed again over SWD
([LilyGO documentation](https://github.com/Xinyuan-LilyGO/T-Echo/blob/b3cd375f9056c6063ee4acac5048fab0455e0566/bootloader/README.MD)).

**The T-Echo refuses Bluetooth connections.** The pairing keys no longer match. Remove the T-Echo from the
Bluetooth device list of the phone or computer and connect again. If that does not help, erase the keys on the
T-Echo: press reset, and when the start screen flickers, hold the bottom-left button until the menu appears. All
other devices then have to be paired again.

## License

MIT, like the original project; `main.c` is under Nordic Semiconductor's license, see [COPYING](COPYING).
Changes in this fork © 2026 SP9TKN, also under the MIT license. The fonts in [docs/fonts](docs/fonts) (Inter,
Space Grotesk) are under the SIL Open Font License 1.1.

**Tools:** developed with [Claude Code](https://claude.com/claude-code).
