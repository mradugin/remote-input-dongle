#!/usr/bin/env python3
"""BLE NUS <-> hardware UART test across baud rates and packet sizes.

Connects to the dongle over BLE, switches the NUS stream to Hardware, sets
the UART params, and echoes data between BLE and a USB-UART adapter wired to
the dongle's TX/RX pins. Restores the USB stream at the end.
"""
import argparse
import asyncio
import os
import sys
import time

import serial
from bleak import BleakClient, BleakScanner

NUS_SERVICE = "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
NUS_RX = "6e400002-b5a3-f393-e0a9-e50e24dcca9e"   # write: BLE -> stream
NUS_TX = "6e400003-b5a3-f393-e0a9-e50e24dcca9e"   # notify: stream -> BLE
EXT_STREAM = "6b577401-599b-496c-9b72-b08603cc3df1"
EXT_PARAMS = "6b577402-599b-496c-9b72-b08603cc3df1"


class Rx:
    def __init__(self):
        self.buf = bytearray()
        self.event = asyncio.Event()

    def on_notify(self, _sender, data: bytearray):
        self.buf += data
        self.event.set()

    async def take(self, n, timeout):
        deadline = time.monotonic() + timeout
        while len(self.buf) < n:
            left = deadline - time.monotonic()
            if left <= 0:
                break
            self.event.clear()
            try:
                await asyncio.wait_for(self.event.wait(), left)
            except asyncio.TimeoutError:
                break
        out = bytes(self.buf[:n])
        del self.buf[:n]
        return out


def serial_read_exact(ser, n, timeout):
    deadline = time.monotonic() + timeout
    out = bytearray()
    while len(out) < n and time.monotonic() < deadline:
        chunk = ser.read(n - len(out))
        if chunk:
            out += chunk
    return bytes(out)


def transfer_timeout(size, baud):
    # 10 bits per byte on the wire, plus BLE slack
    return size * 10 / baud * 2 + 3.0


async def ble_write(client, data, chunk):
    for i in range(0, len(data), chunk):
        await client.write_gatt_char(NUS_RX, data[i:i + chunk], response=False)


async def run_case(client, rx, ser, baud, size, budget_s, chunk):
    """Returns dict with results for both directions."""
    res = {}
    # Bytes per direction: bounded by what the UART can move in budget_s
    total = max(size, min(int(baud / 10 * budget_s), 64 * 1024))
    packets = max(1, total // size)

    # BLE -> UART
    ser.reset_input_buffer()
    errors = 0
    ok_bytes = 0
    t0 = time.monotonic()
    for _ in range(packets):
        payload = os.urandom(size)
        await ble_write(client, payload, chunk)
        got = await asyncio.get_running_loop().run_in_executor(
            None, serial_read_exact, ser, size, transfer_timeout(size, baud))
        if got == payload:
            ok_bytes += size
        else:
            errors += 1
            # resync: let in-flight data land, then flush
            await asyncio.sleep(transfer_timeout(size, baud) / 2)
            ser.reset_input_buffer()
    dt = time.monotonic() - t0
    res["ble->uart"] = (packets, errors, ok_bytes, ok_bytes / dt if dt else 0)

    # UART -> BLE
    rx.buf.clear()
    errors = 0
    ok_bytes = 0
    t0 = time.monotonic()
    for _ in range(packets):
        payload = os.urandom(size)
        ser.write(payload)
        got = await rx.take(size, transfer_timeout(size, baud))
        if got == payload:
            ok_bytes += size
        else:
            errors += 1
            await asyncio.sleep(transfer_timeout(size, baud) / 2)
            rx.buf.clear()
    dt = time.monotonic() - t0
    res["uart->ble"] = (packets, errors, ok_bytes, ok_bytes / dt if dt else 0)
    return res


async def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--uart", required=True, help="USB-UART adapter port wired to the dongle TX/RX")
    ap.add_argument("--bauds", default="9600,57600,115200,230400,460800,921600")
    ap.add_argument("--sizes", default="16,64,244,512,1024,2048")
    ap.add_argument("--budget", type=float, default=4.0,
                    help="approx seconds of UART time per case and direction")
    ap.add_argument("--name", default="Remote Input")
    args = ap.parse_args()
    bauds = [int(b) for b in args.bauds.split(",")]
    sizes = [int(s) for s in args.sizes.split(",")]

    print("Scanning...", flush=True)
    dev = await BleakScanner.find_device_by_filter(
        lambda d, ad: (d.name or "").startswith(args.name) or NUS_SERVICE in ad.service_uuids,
        timeout=15)
    if not dev:
        print("Dongle not found (is another app still connected?)")
        return 2
    print(f"Found {dev.name} {dev.address}", flush=True)

    rx = Rx()
    async with BleakClient(dev) as client:
        chunk = client.services.get_characteristic(NUS_RX).max_write_without_response_size
        print(f"Connected, MTU {client.mtu_size}, write chunk {chunk}", flush=True)
        await client.start_notify(NUS_TX, rx.on_notify)

        await client.write_gatt_char(EXT_STREAM, b"Hardware", response=True)
        stream = await client.read_gatt_char(EXT_STREAM)
        print(f"Stream: {stream.decode()}", flush=True)

        summary = []
        try:
            for baud in bauds:
                await client.write_gatt_char(EXT_PARAMS, f"{baud},8,N,1".encode(), response=True)
                params = (await client.read_gatt_char(EXT_PARAMS)).decode()
                print(f"\n=== baud {baud}  (dongle params: {params})", flush=True)
                with serial.Serial(args.uart, baud, timeout=0.05) as ser:
                    await asyncio.sleep(0.2)
                    ser.reset_input_buffer()
                    for size in sizes:
                        r = await run_case(client, rx, ser, baud, size, args.budget, chunk)
                        for direction, (n, err, okb, bps) in r.items():
                            line = (f"  size {size:5d}  {direction:9s}  packets {n:4d}  "
                                    f"errors {err:3d}  {bps/1024:7.1f} KB/s")
                            print(line, flush=True)
                            summary.append((baud, size, direction, n, err, bps))
        finally:
            await client.write_gatt_char(EXT_PARAMS, b"115200,8,N,1", response=True)
            await client.write_gatt_char(EXT_STREAM, b"USB", response=True)
            print("\nRestored stream USB, 115200,8,N,1")

    failed = [s for s in summary if s[4]]
    print(f"\nCases: {len(summary)}, with errors: {len(failed)}")
    for baud, size, direction, n, err, _ in failed:
        print(f"  FAIL baud {baud} size {size} {direction}: {err}/{n} packets bad")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(asyncio.run(main()))
