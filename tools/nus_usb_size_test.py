#!/usr/bin/env python3
"""BLE NUS <-> dongle USB CDC stress test across packet sizes.

For each size: BLE->USB, USB->BLE (ping-pong, every packet verified), then both
directions concurrently. Finishes with a random-size concurrent run.
"""
import argparse
import asyncio
import os
import random
import sys
import time

import serial
from bleak import BleakClient, BleakScanner

NUS_SERVICE = "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
NUS_RX = "6e400002-b5a3-f393-e0a9-e50e24dcca9e"
NUS_TX = "6e400003-b5a3-f393-e0a9-e50e24dcca9e"
EXT_STREAM = "6b577401-599b-496c-9b72-b08603cc3df1"
TIMEOUT = 5.0


class Rx:
    def __init__(self):
        self.buf = bytearray()
        self.event = asyncio.Event()

    def on_notify(self, _s, data):
        self.buf += data
        self.event.set()

    async def take(self, n, timeout=TIMEOUT):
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


def usb_read_exact(ser, n, timeout=TIMEOUT):
    deadline = time.monotonic() + timeout
    out = bytearray()
    while len(out) < n and time.monotonic() < deadline:
        c = ser.read(n - len(out))
        if c:
            out += c
    return bytes(out)


class Stats:
    def __init__(self):
        self.packets = self.errors = self.bytes = 0
        self.max_lat = 0.0
        self.t0 = time.monotonic()
        self.first_err = None

    def add(self, ok, size, lat, detail=""):
        self.packets += 1
        if ok:
            self.bytes += size
            self.max_lat = max(self.max_lat, lat)
        else:
            self.errors += 1
            if self.first_err is None:
                self.first_err = detail

    def line(self, label):
        dt = time.monotonic() - self.t0
        s = (f"  {label:22s} packets {self.packets:5d}  errors {self.errors:3d}  "
             f"{self.bytes / dt / 1024 if dt else 0:6.1f} KB/s  max lat {self.max_lat * 1000:6.0f} ms")
        if self.first_err:
            s += f"  first error: {self.first_err}"
        return s


async def ble_write(client, data, chunk):
    for i in range(0, len(data), chunk):
        await client.write_gatt_char(NUS_RX, data[i:i + chunk], response=False)


async def ble_to_usb(client, ser, sizes, duration, chunk, st):
    loop = asyncio.get_running_loop()
    end = time.monotonic() + duration
    while time.monotonic() < end:
        size = random.choice(sizes)
        payload = os.urandom(size)
        t = time.monotonic()
        await ble_write(client, payload, chunk)
        got = await loop.run_in_executor(None, usb_read_exact, ser, size)
        ok = got == payload
        st.add(ok, size, time.monotonic() - t, f"size {size}, got {len(got)}")
        if not ok:
            await asyncio.sleep(1.0)
            ser.reset_input_buffer()


async def usb_to_ble(rx, ser, sizes, duration, st):
    loop = asyncio.get_running_loop()
    end = time.monotonic() + duration
    while time.monotonic() < end:
        size = random.choice(sizes)
        payload = os.urandom(size)
        t = time.monotonic()
        await loop.run_in_executor(None, ser.write, payload)
        got = await rx.take(size)
        ok = got == payload
        st.add(ok, size, time.monotonic() - t, f"size {size}, got {len(got)}")
        if not ok:
            await asyncio.sleep(1.0)
            rx.buf.clear()


async def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--usb", required=True, help="serial port, e.g. /dev/cu.usbmodemXXXX")
    ap.add_argument("--sizes", default="1,16,64,63,65,244,512,513,1024,2048,4096")
    ap.add_argument("--duration", type=float, default=10.0, help="seconds per phase")
    ap.add_argument("--random-duration", type=float, default=60.0)
    args = ap.parse_args()
    sizes = [int(s) for s in args.sizes.split(",")]

    dev = await BleakScanner.find_device_by_filter(
        lambda d, a: (d.name or "").startswith("Remote Input") or NUS_SERVICE in a.service_uuids, timeout=15)
    if not dev:
        print("Dongle not found")
        return 2
    rx = Rx()
    failed = []
    async with BleakClient(dev) as client:
        chunk = client.services.get_characteristic(NUS_RX).max_write_without_response_size
        await client.start_notify(NUS_TX, rx.on_notify)
        stream = (await client.read_gatt_char(EXT_STREAM)).decode()
        print(f"Connected {dev.name}, MTU {client.mtu_size}, write chunk {chunk}, stream {stream}", flush=True)
        with serial.Serial(args.usb, 115200, timeout=0.05) as ser:
            await asyncio.sleep(0.3)
            ser.reset_input_buffer()
            rx.buf.clear()

            phases = [(f"size {s}", [s]) for s in sizes]
            phases.append(("random 1-4096", list(range(1, 4097))))
            for label, sz in phases:
                dur = args.random_duration if label.startswith("random") else args.duration
                print(f"\n=== {label}", flush=True)
                a, b = Stats(), Stats()
                await ble_to_usb(client, ser, sz, dur, chunk, a)
                print(a.line("BLE->USB"), flush=True)
                await usb_to_ble(rx, ser, sz, dur, b)
                print(b.line("USB->BLE"), flush=True)
                c, d = Stats(), Stats()
                await asyncio.gather(ble_to_usb(client, ser, sz, dur, chunk, c),
                                     usb_to_ble(rx, ser, sz, dur, d))
                print(c.line("both: BLE->USB"), flush=True)
                print(d.line("both: USB->BLE"), flush=True)
                for name, st in (("BLE->USB", a), ("USB->BLE", b), ("both BLE->USB", c), ("both USB->BLE", d)):
                    if st.errors:
                        failed.append((label, name, st.errors, st.packets, st.first_err))

    print(f"\nPhases with errors: {len(failed)}")
    for f in failed:
        print(f"  FAIL {f[0]} {f[1]}: {f[2]}/{f[3]} bad, first: {f[4]}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(asyncio.run(main()))
