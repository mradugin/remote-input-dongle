#!/usr/bin/env python3
"""Print the dongle's UART0 debug log (via a USB-UART adapter) with timestamps."""
import argparse
import sys
import time

import serial


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", required=True, help="USB-UART adapter port, e.g. /dev/cu.usbserial-XXXX")
    ap.add_argument("--baud", type=int, default=115200)
    args = ap.parse_args()
    with serial.Serial(args.port, args.baud, timeout=0.5) as s:
        while True:
            line = s.readline()
            if line:
                sys.stdout.write(time.strftime("%H:%M:%S ") + line.decode(errors="replace"))
                sys.stdout.flush()


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
