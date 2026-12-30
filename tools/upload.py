"""Upload a private .ymap file over USB and check the persisted view after restart."""
import argparse
from pathlib import Path
import time
import zlib

import serial


def connect(port):
    dev = serial.Serial(port=None, baudrate=115200, timeout=2, write_timeout=3)
    dev.dtr = dev.rts = False
    dev.port = port
    dev.open()
    return dev


def ask(dev, command, prefix):
    dev.write((command+"\n").encode("ascii"))
    deadline = time.monotonic()+5
    while time.monotonic() < deadline:
        line = dev.readline().decode("ascii", errors="ignore").strip()
        if line.startswith("ERR "):
            raise RuntimeError(line)
        if line == prefix or line.startswith(prefix+" "):
            return line
    raise RuntimeError("No acknowledgement: "+prefix)


def upload(dev, blob):
    if not 20 <= len(blob) <= 5600 or blob[:4] != b"YK02":
        raise ValueError("Expected a YK02 map")
    crc = f"{zlib.crc32(blob[:-4]):08x}"
    if int.from_bytes(blob[-4:], "little") != int(crc,16):
        raise ValueError("Map checksum failed")
    if ask(dev,"VIEW?","VIEW").split()[1] == crc:
        return crc
    ask(dev, "BEGIN "+str(len(blob)), "ACK 0")
    for offset in range(0,len(blob),192):
        chunk = blob[offset:offset+192]
        ask(dev, "HEX "+chunk.hex(), "ACK "+str(offset+len(chunk)))
    ask(dev, "COMMIT", "SAVED "+crc)
    return crc


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port")
    parser.add_argument("file",type=Path)
    args=parser.parse_args()
    blob=args.file.read_bytes()
    with connect(args.port) as dev:
        time.sleep(2)
        dev.reset_input_buffer()
        crc=upload(dev,blob)
    time.sleep(3)
    for _ in range(6):
        try:
            with connect(args.port) as dev:
                time.sleep(2)
                print(ask(dev,"VIEW?","VIEW "+crc))
                return
        except (OSError,RuntimeError):
            time.sleep(1)
    raise SystemExit("Could not verify view after restart. Check the USB port.")


if __name__=="__main__":
    main()
