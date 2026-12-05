# T-Echo LoRa-APRS – SP9TKN fork

Fork of [cfr34k/t-echo-lora-aprs](https://github.com/cfr34k/t-echo-lora-aprs), the LoRa-APRS firmware for the
LilyGO T-Echo by Thomas Kolb (DL5TKL). It adds a web configurator, APRS text messages, a map of heard stations
with your speed and heading, metric or imperial units, a temperature-dependent calibration of the BME280 sensor,
a local time zone, firmware updates from the configurator and some fixes. Everything of the original firmware
keeps working; the original documentation follows [below](#lora-aprs-firmware-for-lilygo-t-echo).

Polish version of this page: [README.pl.md](README.pl.md).

<img src="doc/photos/t-echo.jpg" width="420" alt="LilyGO T-Echo running this firmware">

**Web configurator: <https://sp9tkn.github.io/t-echo-lora-aprs/>** – settings, messages, sensor calibration and
firmware updates over Bluetooth, directly in Chrome or Edge (Windows, Android, macOS, Linux). Install it as an app
and it also works offline. Demo mode with a simulated T-Echo: <https://sp9tkn.github.io/t-echo-lora-aprs/#demo>.

## What is new in this fork

- **Web configurator** ([docs/index.html](docs/index.html)): callsign, comment, symbol, LoRa radio with presets
  (Poland, Europe, United Kingdom), packet options, comment interval, time zone, units, Circles screen. Saves only
  what changed, reads it back to verify, and tells whether a reset is needed. A progress bar shows every step of
  the connection. Works from the hosted page, as an installed app that also works offline (Android and PC), or
  as a single local file attached to every release. The page loads nothing from other sites (the fonts come with
  it); only the Firmware tab asks GitHub for the latest release.
- **Firmware updates** in the configurator (tab *Firmware*): shows the version on the T-Echo and the latest
  release, downloads the UF2 file and restarts the T-Echo into the UF2 bootloader over Bluetooth, with
  step-by-step instructions. The T-Echo shows what to do while the TECHOBOOT drive is open.
- **APRS messages**: the T-Echo receives messages addressed to it and acknowledges them, and sends messages typed
  in the web configurator (up to 4 transmissions until the addressee acknowledges; the receiver is switched on by
  itself while waiting). New screen **Messages** and a Messages tab in the configurator. The 16 newest messages
  are kept; the 8 newest are saved in flash and survive a reset or shutdown (written only when they change, a few
  seconds after the last change).
- **Circles screen**: your position in the middle, north up, up to 4 distance rings (default: one ring at 25 km,
  set in the configurator) and the stations heard in the last hour (age limit adjustable), each with its
  callsign; stations beyond the largest ring are drawn at the edge. Bottom left: your speed; bottom right: your
  heading as an arrow and in degrees (shown above walking speed). While the GNSS is on, the screen is refreshed
  every 15 s (as all screens), and earlier with a partial refresh when the heading changes by 15° or the speed by
  3 km/h, at most every 10 s: every e-paper refresh costs energy.
- **Metric or imperial units** (configurator or menu *GNSS Utilities → Units*): altitude, speed, distances, temperature and pressure
  on all screens. APRS packets keep the units the APRS specification prescribes.
- **BME280 calibration**: a correction table (up to 16 points) indexed by the sensor temperature, for temperature,
  humidity and pressure. Humidity can be recalculated physically for the corrected temperature (dew point).
  Optional heating model: the temperature and humidity corrections only apply while the GNSS is powered and grow
  as the T-Echo warms up (first-order model with a configurable time constant); the pressure correction always
  applies. Corrected values are marked with `*` on the weather screen and used in the APRS weather report.
  The configurator shows the live sensor readings and helps to add measurement points.
- **Time zone** for the clock screen: UTC, CET/CEST with automatic EU daylight saving time or a fixed offset
  (menu *GNSS Utilities → Time zone*); in the configurator any offset, with or without EU daylight saving time.
  APRS packets stay in UTC.
- **Comment interval**: automatic (as before), in every frame or in every n-th frame
  (menu *APRS Config → Advanced → Comment*).
- **Keep GNSS powered** is remembered after shutdown and reset.
- **Polish LoRa-APRS parameters**: updating from a build of the `settings_for_poland` branch (434.855 MHz, SF9,
  CR 4/7) keeps these modulation parameters instead of falling back to SF12.
- Fixes: flash garbage collection for the settings storage (settings could stop saving), a failed settings write
  no longer blocks all further writes, a new LoRa packet no longer overwrites the buffer of a transmission in
  progress.
- Windows build script ([build_win.ps1](build_win.ps1)) and a screen renderer ([test/screens](test/screens)) that
  draws every screen with the real display code (the pictures below).

## Screens

| | | | |
|:-:|:-:|:-:|:-:|
| <img src="doc/screenshots/rendered/01_startup.png" width="190"><br>Start screen | <img src="doc/screenshots/rendered/02_gnss_status.png" width="190"><br>GNSS status | <img src="doc/screenshots/rendered/03_tracker.png" width="190"><br>Tracker | <img src="doc/screenshots/rendered/04_rx_overview.png" width="190"><br>Received packets |
| <img src="doc/screenshots/rendered/05_rx_detail.png" width="190"><br>Packet details | <img src="doc/screenshots/rendered/06_clock_weather.png" width="190"><br>Clock (local time) and corrected weather | <img src="doc/screenshots/rendered/07_circles.png" width="190"><br>**Circles** (new) | <img src="doc/screenshots/rendered/08_messages.png" width="190"><br>**Messages** (new) |
| <img src="doc/screenshots/rendered/09_passkey.png" width="190"><br>Bluetooth pairing PIN | <img src="doc/screenshots/rendered/10_menu_main.png" width="190"><br>Main menu | <img src="doc/screenshots/rendered/11_menu_gnss.png" width="190"><br>GNSS Utilities with **Time zone** | <img src="doc/screenshots/rendered/12_menu_aprs.png" width="190"><br>APRS Config |
| <img src="doc/screenshots/rendered/13_menu_aprs_advanced.png" width="190"><br>Advanced with **Comment** interval | <img src="doc/screenshots/rendered/14_menu_info.png" width="190"><br>Info | <img src="doc/screenshots/rendered/15_bootloader.png" width="190"><br>**Firmware update** (new) | <img src="doc/screenshots/rendered/16_clock_weather_imperial.png" width="190"><br>Clock and weather, **imperial** |
| <img src="doc/screenshots/rendered/17_circles_imperial.png" width="190"><br>Circles, **imperial** | <img src="doc/screenshots/rendered/18_tracker_imperial.png" width="190"><br>Tracker, **imperial** | | |

The pictures are rendered by [test/screens](test/screens) from the firmware's own drawing code; callsigns and
positions are made up. Messages screen: 8 lines = the 4 newest messages, `>` sent, `<` received, then the time
and the state (`2/4` = second transmission, `ok` = acknowledged, `rej` = rejected, `fail` = no answer); the touch
button shows older messages. Circles screen: hollow squares are stations beyond the largest ring.

## Web configurator

| | | | |
|:-:|:-:|:-:|:-:|
| <img src="doc/screenshots/web/web_settings.png" width="210"><br>Settings | <img src="doc/screenshots/web/web_messages.png" width="210"><br>Messages | <img src="doc/screenshots/web/web_calibration.png" width="210"><br>Sensor calibration | <img src="doc/screenshots/web/web_firmware.png" width="210"><br>Firmware |

1. **Pair once** (saving settings needs a paired connection; the T-Echo shows a 6-digit PIN):
   - Windows: *Settings → Bluetooth & devices → Add device → Bluetooth → "T-Echo …"* and enter the PIN.
   - Android: the phone asks for the PIN at the first settings read.
2. Open <https://sp9tkn.github.io/t-echo-lora-aprs/> in Chrome or Edge (or the local file `docs/index.html` on a
   PC; on Android the page has to come from an https address). On iPhone use the Bluefy browser.
3. Click **Connect to T-Echo**. A progress bar shows every step; all settings are read automatically.
4. **Offline:** install the page as an app – Android: Chrome menu ⋮ → *Install app*; PC: the install icon in the
   address bar; or the button under *Help → Offline use*. The installed app works without internet, Bluetooth
   included; only the Firmware tab needs internet. On a PC you can also open `t-echo-configurator.html` from the
   [release](https://github.com/SP9TKN/t-echo-lora-aprs/releases) straight from the disk. There is no APK on
   purpose: on a phone the installed page is the app (Chrome adds the icon and keeps it up to date).

## Installation

Download the UF2 files from [Releases](https://github.com/SP9TKN/t-echo-lora-aprs/releases) (or in the
configurator, tab *Firmware*) and put the T-Echo into the bootloader: press reset twice quickly, or, once this
firmware runs, use *Restart into bootloader* in the configurator. A drive *TECHOBOOT* appears; copy the file onto
it:

- `t-echo-lora-aprs-with-sd-….uf2` for the first installation (includes SoftDevice S140 7.2.0),
- `t-echo-lora-aprs-….uf2` for updates of this or the original firmware v1.x.

**Back up `CURRENT.UF2` from the TECHOBOOT drive first.** Your settings (callsign, comment, frequency, calibration,
…) are kept: they live in a flash area that the bootloader does not touch.

## Additions to the Bluetooth settings interface

| ID | Content |
|---|---|
| `0x09` | BME280 correction table (format in [src/wx_calib.h](src/wx_calib.h)) |
| `0x0A` | time zone: int16 offset in minutes, uint8 DST rule (0 none, 1 EU) |
| `0x0B` | comment interval: 0 automatic, n = every n-th position frame |
| `0x0C` | Circles screen: number of rings, station age limit, ring radii in 0.1 km |
| `0x0D` | units on the display: 0 metric, 1 imperial |
| `0x20` (virtual) | live BME280 readout, firmware capabilities, warm-up level |
| `0x21` (virtual) | message list (select: summary, write index: one message) |
| `0x22` (virtual) | send a message (`ADDRESSEE\0text`) |
| `0x0E` | saved messages (internal, not accessible via Bluetooth) |
| `0x23` (virtual) | receiver on/off |
| `0x24` (virtual) | firmware version (select) |
| `0x25` (virtual) | write `0x57`: restart into the UF2 bootloader |

Details are in [src/settings.h](src/settings.h).

## Building

- Windows: `powershell -ExecutionPolicy Bypass -File build_win.ps1 -Clean` (needs xPack arm-none-eabi-gcc 9.3.1,
  MSYS2 make and Python; see the comments in the script). Newer GCC versions fail on warnings in the nRF5 SDK.
- Linux or macOS: `GNU_INSTALL_ROOT=<xPack arm-none-eabi-gcc 9.3.1>/bin/ tools/build_release.sh` (same output as
  the Windows script), or as described in the original documentation below.
- Tests: `make -C test/host` – messages (including saving and restoring), calibration and heating model, time
  zones (checked against the IANA database) and the calibration math of the configurator (needs a C compiler,
  Python 3 and Node.js).
- Screen pictures: `cd test/screens && make && mkdir -p out/raw && ./render_screens out` (needs zlib).
- GitHub Actions ([.github/workflows/build.yml](.github/workflows/build.yml)) builds the firmware and the offline
  page and runs all tests, including the self-test of the configurator, on every push.

## License

MIT, like the original project; `main.c` is under Nordic Semiconductor's license, see [COPYING](COPYING).
Changes in this fork © 2026 SP9TKN, also under the MIT license. The fonts in [docs/fonts](docs/fonts) (Inter,
Space Grotesk) are under the SIL Open Font License 1.1.

**Tools:** developed with [Claude Code](https://claude.com/claude-code).

---

# LoRa-APRS firmware for Lilygo T-Echo

> [!IMPORTANT]
> Remember to create a backup of your original firmware (`CURRENT.UF2`) before you switch to this firmware. See [below](#initial-installation) for details. It is required when you want to return to Meshtastic/SoftRF. If you forgot to create a backup, there is an alternative, more complex, [recovery procedure](https://github.com/cfr34k/t-echo-lora-aprs/issues/30#issuecomment-3091227024) available.

This is a custom firmware for the T-Echo devices made by Lilygo.

With this firmware the T-Echo becomes a LoRa-APRS tracker. The LoRa
transmissions are compatible with the popular
[LoRa-APRS-iGate](https://github.com/lora-aprs/LoRa_APRS_iGate) firmware for
some ESP32-based devices usually used as iGates.

One particular focus of this firmware is to use the low-power capabilites of
the T-Echo. With the standard 800 mAh battery, it achieves more than 10 hours
of active tracking, multiple days of lora reception and 1 to 4 months of
standby (reachable via BLE; standby time depends on hardware configuration).

Please note: if you have questions regarding the usage of this firmware, check
the [FAQ section](#frequently-asked-questions) below before opening an issue.

## Features

- Ultra low power usage:
  - At any point, only the necessary modules are powered.
  - nRF52840 is in deep sleep most of the time.
  - Achieves down to 100 μA standby current with full BLE connectivity
    (depending on hardware assembly variant).
- Tracker/transmitter:
  - Smart beacon: transmissions depend on movement.
  - Configurable TX power up to +22 dBm.
- Receiver:
  - Tries to decode received packets and
  - Displays remote station call sign, location, distance and direction on success.
  - Undecodable packets are displayed as raw text.
- E-Paper display:
  - Support for partial refresh (no flickering; 0.3 s refresh time).
  - Force full refresh (with flickering) every 1 hour to remove artifacts and prevent burn-in.
- GNSS warmup mode:
  - Keeps the GNSS module powered without transmitting LoRa packets.
  - Can be used to achieve a good position fix before enabling the transmitter
    (which might interefere with the GNSS receiver).
- Bluetooth Low Energy:
  - Configure source call sign, APRS symbol, and comment.
  - Notification support for received APRS messages.
  - Secured by BLE 4.0 passkey pairing.

See [the documentation](doc/features.adoc) for details.

### APRS protocol support

- Configurable symbol (through on-screen menu and BLE)
- Human-readable (standard) format support:
  - `!DAO!` for improved latitude/longitude precision (see [APRS 1.2 specification](http://www.aprs.org/aprs12/datum.txt))
  - altitude
- Compressed format support (see [APRS 1.0 specification](http://www.aprs.org/doc/APRS101.PDF))
  - Encodes latitude, longitude, altitude and symbol in only 13 characters
- Everything above can be transmitted and received/decoded!

## Screenshots

Here are some screenshots of version 0.8+ from the [display
simulator](./test/display/) I use to develop the display layout. The data shown
is obviously fake, but the screen layout on the device is identical.

The startup screen:

![Startup screen showing logo and version](doc/screenshots/overlay/startup.webp)

GNSS and tracker status:

![GNSS status](doc/screenshots/overlay/gnss_status.webp)
![Tracker status](doc/screenshots/overlay/tracker_status.webp)

Screen shown when a packet is successfully received and decoded. It shows the course and distance to the other station:

![Received packet screen](doc/screenshots/overlay/rx_detail.webp)

Impressions from the menu system:

![Main menu](doc/screenshots/overlay/menu_top.webp)
![Symbol selection menu](doc/screenshots/overlay/menu_aprs_symbol.webp)

## Disclaimer

I provide this firmware in the hope that it will be useful. However I can not
guarantee that it will work on your device.

**It may even break your device** if you have a different hardware version with a
different pin assignment or power distribution network or other
LoRa/GNSS/display modules. You are using this on your own risk.

**Before you try this firmware, make sure that the pinout in `config/pinout.h`
matches your device!**

## Hardware support

This firmware should support T-Echos with the following components:

- BLE SoC nRF52840
- ePaper display GDEH0154D67 with controller SSD1681
- GNSS module L76K (other NMEA-via-UART capable modules should also work)
- LoRa transceiver SX1262

## Usage

The device is operated using the two free buttons: the touch button on the
top of the device and the push button on the bottom left. The top left button
is the hardware reset button for the SoC.

In any state, the touch button enables the display backlight for three seconds
and refreshes the display.

In normal state (the state entered after firmware boot), a short press on the
lower-left push button switches to the next display state (i.e. tracker state,
GNSS state, received and decoded messages). A long press on this button opens
the menu.

The menu is operated as follows:

- Use the touch button to cycle through the menu items. The selected item is
  displayed in inverted colors (black background and white text).
- A short press on the lower-left push button activates the selected item.
  Changes are applied immediately. Activations means:
  - _on/off_-type items are toggled
  - Submenus are entered (for items with `>`) or left (items starting with `<<<`)
  - Selected values are applied (for example in the symbol selection submenu)


## Building the firmware

**Please note:** [pre-built
binaries](https://github.com/cfr34k/t-echo-lora-aprs/releases) are also
available and strongly recommended. Skip this section if you are using those.

To compile the firmware you need to set up the toolchain for Nordic
Semiconductor’s nRF5 SDK. See [the SDK
documentation](https://infocenter.nordicsemi.com/topic/struct_sdk/struct/sdk_nrf5_latest.html)
for setup instructions. Only compilation via GCC is supported. If you can build
any example from the SDK (located in `nrf5-sdk/examples/`) you should be good
to go.

To compile the firmware, simply run

```sh
make
```

This will give you firmware binaries (ELF and HEX files) that you can use to
directly flash a device via SWD and debug the firmware. All outputs are stored
in a new directory called `_build`.

To generate UF2 files that can be used with the preinstalled bootloader the following commands are available.

```sh
make uf2_sd
```

This generates a complete installation image
(`_build/nrf52840_xxaa_with_sd.uf2`) that can be used to flash devices
currently running a different firmware.

Alternatively, you can create a simple update image with

```sh
make uf2
```

The resulting image (`_build/nrf52840_xxaa.uf2`) can only be used to upgrade
devices that run different versions of this LoRa-APRS firmware. However, it is
much smaller and therefore faster to download and flash.

Just for the sake of completeness: The pre-built binaries are generated with an
additional `make` target that copies the UF2 images above to new names
including the version number (like `t-echo-lora-aprs-v0.6.uf2`). Run it as
follows:

```sh
make release
```

## Flashing the firmware

This firmware is compatible with the [T-Echo’s preinstalled
bootloader](https://github.com/Xinyuan-LilyGO/T-Echo/tree/main/bootloader), so
you can simply install it like an regular firmware update (tested with the
Meshtastic version, not sure about the SoftRF version).

Short reminder: to invoke the bootloader, double-press the reset button and
connect the T-Echo to your PC via USB-C. It should appear as a mass-storage
device called `TECHOBOOT`.

### Initial installation

**Back up your current firmware before installing this firmware.** To do so,
copy the `CURRENT.UF2` from the T-Echo’s mass storage device `TECHOBOOT` to
your PC.

When you first install the LoRa-APRS firmware, you must also install the
correct SoftDevice (Bluetooth stack).  Therefore, download the latest
`t-echo-lora-aprs-with-sd-vX.Y.uf2` from the [Releases
page](https://github.com/cfr34k/t-echo-lora-aprs/releases) (or use the one you
built yourself) which contains both the SoftDevice and the regular firmware
build. Copy `t-echo-lora-aprs-with-sd-vX.Y.uf2` to the `TECHOBOOT`. When the
copy operation is complete, the device should disconnect, reset, and boot the
LoRa-APRS firmware.

After initial installation, **you have to configure your call sign to be able to
transmit LoRa packets** (see _Configuring the firmware_ below).

### Normal updates

If the SoftDevice is unchanged, only the firmware part needs to be updated. To
do so, [download](https://github.com/cfr34k/t-echo-lora-aprs/releases) or build
`t-echo-lora-aprs-vX.Y.uf2`. Copy that file to `TECHOBOOT` and you are done.

## Configuring the firmware

There are two ways to configure certain aspects of the firmware: via Bluetooth
LE and via the on-screen menu.

### Via the menu

The following aspects are configurable via the menu:

- Status of tracker, receiver and GNSS warmup
- APRS symbol (limited selection)
- Transmission power

### Via Bluetooth LE

Via BLE you can set the following directly:

- Source call sign
- APRS symbol (free selection of symbol table and icon)
- APRS comment (free text)

The source call sign must be set to be able to transmit APRS packets.

All other settings can be modified through a generic interface.

See [the manual](doc/manual.adoc) for details about the service and characteristic UUIDs and data formats.


#### Python-based client

A simple Python script based on the [Bleak BLE
library](https://bleak.readthedocs.io/en/stable/index.html) is available for
configuring the device. It should work on any platform that Bleak works on, but
I can only test it on Linux.

To use the script, first install the correct version of Bleak (consider using a
[Python Virtual Environment](https://docs.python.org/3/library/venv.html)):

```sh
pip install -r tools/ble_client/requirements.txt
```

Then, run the script:

```sh
cd tools/ble_client/
./techo_client.py
```

The script provides a simple menu system with indexed entries. To select an
entry, just type the corresponding index when prompted to do so.

When started, the script will first scan for T-Echos and list all that were
found. You pick one and the script connects to it. You can then select from
various actions, including listing and changing the current settings.

#### Generic configuration options

If you cannot use the Python script described above, you can try a generic BLE
exploration/debugging app like [nRF Connect for
Mobile](https://www.nordicsemi.com/Products/Development-tools/nRF-Connect-for-mobile)
to write the available BLE characteristics.

## Frequently Asked Questions

### How to I switch to another/the original firmware?

If you tried to flash another firmware, but it does not boot after you had my
firmware installed, please flash your backup of `CURRENT.UF2` first. That
reliably resets the flash contents to whatever was delivered with your T-Echo
and should always restore it to a working state.

If you don’t have the backup file, well, that’s a problem. You can try using
the one I created from one of my devices (see [this
comment](https://github.com/cfr34k/t-echo-lora-aprs/issues/7#issuecomment-1387688548)
), but I cannot guarantee anything.

If you still cannot get the T-Echo to boot again, you can try re-flashing the
bootloader (see [documentation by
LilyGo](https://github.com/Xinyuan-LilyGO/T-Echo/blob/b3cd375f9056c6063ee4acac5048fab0455e0566/bootloader/README.MD)).
You need to connect an SWD programmer to do that.

### I cannot connect via Bluetooth anymore. / The T-Echo refuses BLE connections.

Probably the BLE security keys are messed up. The T-Echo refuses any connection
with a wrong or missing key. Try the following:

- Remove the T-Echo from your phone’s or computer’s Bluetooth device list. That
  removes the keys on that side. Then try to connect again.
- If it still does not work, clear the keys on the T-Echo as follows:
  - Press the reset button once.
  - When the startup screen starts flickering, press and hold the bottom
    button. Hold the bottom button until the menu screen appears.
  - Release the bottom button. The keys should now be erased and you should be
    able to connect.

Please note that if you remove the keys from the T-Echo, any other device you
used to connect before will no longer be able to connect. You have to remove
the T-Echo connection from all other devices.

## License

For license information, see [COPYING](COPYING).
