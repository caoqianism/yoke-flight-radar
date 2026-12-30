"""Configure the radar over the ESP32-C3 native USB port. No settings files."""
import argparse
from getpass import getpass
import json
import time

import serial


def command():
    ssid = input("Wi-Fi SSID: ")
    password = getpass("WPA2 password (hidden): ")
    url = input("Receiver HTTP URL including /data/aircraft.json: ").strip()
    lat = float(input("Center latitude (-90..90): "))
    lon = float(input("Center longitude (-180..180): "))
    radius = int(input("Range km [45]: ") or "45")
    offset = int(input("UTC offset in minutes [480]: ") or "480")
    brightness = int(input("Brightness % [65]: ") or "65")
    if not (1 <= len(ssid.encode()) <= 32 and 8 <= len(password.encode()) <= 63):
        raise SystemExit("SSID or password length invalid (UTF-8 bytes).")
    if not (url.startswith("http://") and 7 < len(url.encode()) <= 160 and
            not any(c in url for c in "@?# \r\n\t")):
        raise SystemExit("Use an HTTP receiver on a trusted LAN without credentials or query parameters.")
    if not (-90 <= lat <= 90 and -180 <= lon <= 180 and 10 <= radius <= 150
            and -720 <= offset <= 840 and 5 <= brightness <= 100):
        raise SystemExit("Invalid center, range, UTC offset or brightness.")
    config = dict(ssid=ssid, password=password, url=url, lat=lat, lon=lon,
                  range=radius, utc_minutes=offset, brightness=brightness)
    return "SET " + json.dumps(config, ensure_ascii=False, separators=(",", ":"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="Native USB serial port")
    parser.add_argument("--reset", action="store_true", help="Remove only the radar settings")
    args = parser.parse_args()
    line = "RESET" if args.reset else command()
    with serial.Serial(port=None, baudrate=115200, timeout=4, write_timeout=3) as dev:
        dev.dtr = dev.rts = False
        dev.port = args.port
        dev.open()
        time.sleep(2)
        dev.reset_input_buffer()
        dev.write((line + "\n").encode())
        if dev.readline().strip() != b"YOKE OK":
            raise SystemExit("No acknowledgement. Check USB port, firmware and NVS.")
    print("Saved. Yoke will restart.")


if __name__ == "__main__":
    main()
