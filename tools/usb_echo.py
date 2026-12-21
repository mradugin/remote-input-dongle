#!/usr/bin/env python3
"""Echo everything received on the dongle's USB CDC port back to it.

Used with nus_throughput_test.py --loopback on another machine (e.g. a Windows
PC as the BLE central): BLE -> USB -> this echo -> USB -> BLE.
"""
import argparse
import time

import serial


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--usb", required=True, help="dongle USB CDC port, e.g. /dev/cu.usbmodemXXXX")
    args = ap.parse_args()
    total = 0
    last = time.monotonic()
    with serial.Serial(args.usb, 115200, timeout=0.01, write_timeout=5) as ser:
        print(f"Echoing on {args.usb}, Ctrl-C to stop", flush=True)
        while True:
            data = ser.read(65536)
            if data:
                ser.write(data)
                total += len(data)
            now = time.monotonic()
            if now - last >= 5 and total:
                print(f"{total / (now - last) / 1024:6.1f} KB/s echoed", flush=True)
                total = 0
                last = now


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
