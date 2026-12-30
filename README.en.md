# Yoke Flight Radar

**[Open web setup](https://caoqianism.github.io/yoke-flight-radar/?lang=en) · [中文说明](README.md) · [RC3 UI3a offline kit](https://github.com/caoqianism/yoke-flight-radar/releases/tag/v1.0.0-rc3-ui3a)**

Turn a ChipYoke c3mini into a 320 × 240 desktop flight display. View nearby aircraft on a square or circular map, follow trails, and highlight flights projected to pass overhead.

![Simulated flights over San Francisco Bay](docs/radar.gif)

This preview uses simulated aircraft. The device needs your own receiver or compatible service for live flights. It does not receive ADS-B directly. Use it for display only.

## Reading the display

Only the gold aircraft carries a callsign on the map. It matches the sidebar and can cover a place name to stay visible. The nose points along the reported track. Pale blue indicates altitude below 3,000 m. A square indicates unknown track. The sweep takes six seconds. Each aircraft stays selected for 30 seconds even if the feed reorders it. Overhead and countdown alerts take priority. Departed or expired tracks drop out immediately.

Between live reports, the display estimates motion from track and ground speed for up to 35 seconds for relative positions and 10 seconds otherwise. Aircraft may pause if updates are delayed. Alerts and counts still use reported positions.

Mint arrows point inward and orange arrows point outward at predicted crossings of the square or circular display boundary. Up to four separated markers cover the next 120 seconds, assuming constant track and ground speed above 100 km/h. Inbound alerts require coverage beyond the display. Flights outside the view do not increase the AC count. Turns and delayed reports can change the estimate.

## Web setup

Use desktop Chrome or Edge on the computer physically connected to the Yoke. Close serial monitors and connect a USB data cable to the native USB Serial/JTAG port. Select the Espressif port when prompted. Use the language switch in the header to change between English and Chinese. The web setup needs no Python installation.

1. **[Install RC3 UI3a](https://caoqianism.github.io/yoke-flight-radar/?lang=en)**. Skip this if RC3 UI3a is already running. Check the hardware and [recovery procedure](#recovery) first. Installation replaces the bootloader, partition table and app. Existing data may be lost. The browser checks the chip, protection settings and flash capacity, then downloads a full backup. Make sure it is 4,194,304 bytes before confirming. Keep USB connected through verification and restart.
2. **[Connect Wi-Fi](https://caoqianism.github.io/yoke-flight-radar/?lang=en#wifi)**. Enter a 2.4 GHz WPA2 network, [feed URL](#feed) and observation center. Use decimal WGS84 coordinates, with negative values for south and west. Set the UTC offset in minutes and display brightness under advanced settings. Saving resets the previous map. Skip this step to retain network settings or try demo mode on a fresh device.
3. **[Choose a map](https://caoqianism.github.io/yoke-flight-radar/?lang=en#map)**. Replace the Shanghai sample with your location. Select a square or circle, set 25, 45, 90 or 120 km to the outer scale, and choose trails, roads and a 3, 5 or 8 km alert. Square corners extend farther. Write via USB and wait for the map checksum. Select **Read status** to check the feed. You can change maps without reinstalling.

The web installer uses [esptool-js](https://github.com/espressif/esptool-js) and [Web Serial](https://developer.chrome.com/docs/capabilities/serial). Firmware and scripts are hosted with the page. Credentials, feed URL and map settings are sent over USB. The device stores settings without encryption. Backups may contain passwords. Map exports contain coordinates. Keep these files private. Location services are provided by your browser.

RC3 UI3a reads existing maps. Regenerate and write a square map for antialiased place names. Disable **Smooth labels** for older RC2 firmware. Circular maps use standard labels. Dense maps may show fewer labels. English prefers GeoJSON name_en, NAME_EN or name:en. Chinese prefers name_zh or name:zh. Missing translations fall back to the original name.

The atlas uses [Natural Earth](https://www.naturalearthdata.com/) at 1:10m. Some boundaries and towns are missing. Add local WGS84 GeoJSON layers for detail. A grid is used where there are no matching features. Browsers without Web Serial can still preview and export maps.

## Feed

Use a reachable HTTP or HTTPS URL without credentials, queries or fragments, up to 160 bytes. Only use HTTP on a trusted network. The device expects an uncompressed HTTP 200 JSON response up to 48 KiB, with no redirects. HTTPS requires a working clock and a trusted certificate.

- **readsb / dump1090**. Example `http://receiver/data/aircraft.json`. Supply Unix seconds in `now` and an `aircraft` array. Entries need `hex`, `lat`, `lon` and `seen_pos`. Optional fields include `flight`, `t`, `alt_baro`, `gs`, `track`, `from` and `to`.
- **Legacy Yoke relay**. Supply Unix seconds in `ts` and an `ac` array of rows with ID, callsign, route, type, km east, km south, track, altitude in meters and speed in km/h. Set a fixed relay origin if it differs from the initial observation center.

LIVE means a valid snapshot was received. CLEAR SKY means no qualifying targets. If timestamps stop advancing, stale aircraft disappear. For FEED ERR or TOO BIG, check the URL, JSON and response size. For NVS ERR, check storage and partitions before making changes.

## Recovery

Supported hardware is ChipYoke c3mini, ESP32-C3, 4 MB flash, native USB Serial/JTAG and a landscape ST7789 panel. GPIO assignments are SCLK 4, MOSI 6, CS 7, DC 3, RST 2 and BL 21. Stop if the board, flash layout or protection settings are uncertain. Do not use the installer on secure-boot or encrypted boards.

If USB fails, close other serial tools and try another data cable. If available, hold BOOT, tap RESET, release BOOT and reconnect. After manual download mode, unplug and reconnect once writing has finished.

To restore the **same unencrypted board**, use its own verified 4 MiB backup. This overwrites all subsequent data. Replace PORT and the private backup filename below.

```sh
python -m pip install 'esptool>=4.8,<5' pyserial
python -m serial.tools.list_ports
python -m esptool --chip esp32c3 --port PORT write_flash 0x0 yoke-private-BACKUP.bin
```

For offline setup, extract the [RC3 UI3a ZIP](https://github.com/caoqianism/yoke-flight-radar/releases/tag/v1.0.0-rc3-ui3a). Use `python tools/setup.py PORT` for network settings, then `tools/map.html` or `python tools/upload.py PORT file.ymap` for the map. The standalone map UI is in Chinese.

## Panel typography

The sidebar uses a 4-bit subset of [Barlow Semi Condensed](https://github.com/google/fonts/tree/main/ofl/barlowsemicondensed) under the [SIL OFL 1.1](licenses/Barlow-OFL.txt). Seconds next to LIVE show the feed age. Normal builds use the included glyphs. See `tools/panel_font.py` to regenerate them.

## Verification

RC3 UI3a was written to the application partition of one ChipYoke c3mini and checked byte for byte. A 45 km square map, saved Wi-Fi and live updates remained active. In nine captured frames across two live updates, the gold callsign matched the sidebar. Both switched together after about 30 seconds. RC3 UI3a web installation was exercised with a simulated serial device.

On one ChipYoke c3mini, Chrome for Testing on Linux completed a full RC2 installation via native USB. The 4 MiB browser backup matched an independent flash dump. The browser verified the three written images, saved network settings using existing factory Wi-Fi slots, then wrote and verified a custom 45 km square map. Live snapshots were checked against the feed. Manual entry of new credentials was tested with simulated serial only. Other board revisions and long-term reliability remain unverified.

Opening a serial port can restart this device. The setup page keeps the same port open for up to 25 seconds while checking network status. See [web build notes](https://github.com/caoqianism/yoke-flight-radar/blob/v1.0.0-rc3-ui3a/web/README.md).

## License

The project's original code is available under the [MIT License](LICENSE), copyright 2026 caoqianism. Barlow glyphs use the [SIL OFL 1.1](licenses/Barlow-OFL.txt). Third-party components retain their own terms. See [web notices](https://caoqianism.github.io/yoke-flight-radar/licenses.txt) and the map attribution above. The code license does not cover flight feeds.
