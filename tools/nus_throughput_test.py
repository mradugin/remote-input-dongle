#!/usr/bin/env python3
"""Bidirectional streaming throughput test: BLE NUS <-> dongle USB CDC or hardware UART.

With --usb the dongle's USB CDC port is the stream. With --uart the NUS stream is
switched to Hardware at --baud, and a USB-UART adapter wired to the dongle's UART0
(GPIO43 TX, GPIO44 RX) is the other end; the USB stream is restored at the end.
With --loopback no serial port is opened here: run usb_echo.py on the machine the
dongle's USB port is plugged into, and data makes the round trip
BLE -> USB -> echo -> USB -> BLE (e.g. to test another BLE central such as Windows).

Both directions stream a known byte pattern at the same time, each at a target
rate (0 = as fast as possible). Receivers check every byte against the pattern.
Reports achieved throughput, lost/corrupt bytes and the first mismatch offset.

BLE writes wait for CoreBluetooth's canSendWriteWithoutResponse, as the app does
(bleak itself ignores it and CoreBluetooth then drops writes); --no-flow disables that.
"""
import argparse
import asyncio
import random
import sys
import threading
import time

import serial
from bleak import BleakClient, BleakScanner

NUS_SERVICE = "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
NUS_RX = "6e400002-b5a3-f393-e0a9-e50e24dcca9e"
NUS_TX = "6e400003-b5a3-f393-e0a9-e50e24dcca9e"
EXT_STREAM = "6b577401-599b-496c-9b72-b08603cc3df1"
EXT_PARAMS = "6b577402-599b-496c-9b72-b08603cc3df1"

FLOW = True
PATTERN_LEN = 1 << 22
PAT_A = random.Random(1).randbytes(PATTERN_LEN)  # BLE -> USB
PAT_B = random.Random(2).randbytes(PATTERN_LEN)  # USB -> BLE


def pat(p, off, n):
    off %= PATTERN_LEN
    out = p[off:off + n]
    while len(out) < n:
        out += p[:n - len(out)]
    return out


class Checker:
    def __init__(self, p):
        self.p = p
        self.received = 0
        self.mismatch = None
        self.lock = threading.Lock()

    def feed(self, data):
        with self.lock:
            if self.mismatch is None and data != pat(self.p, self.received, len(data)):
                exp = pat(self.p, self.received, len(data))
                i = next(i for i in range(len(data)) if data[i] != exp[i])
                self.mismatch = self.received + i
            self.received += len(data)


async def ble_sender(client, chunk, rate, duration, sent):
    t0 = time.monotonic()
    end = t0 + duration
    while time.monotonic() < end:
        if rate:
            ahead = sent[0] - rate * (time.monotonic() - t0)
            if ahead > 0:
                await asyncio.sleep(ahead / rate)
                continue
        if FLOW:
            # Like the app: only write when CoreBluetooth can take it (bleak doesn't check)
            # macOS/CoreBluetooth only; other backends write as fast as asked
            per = getattr(client._backend, "_peripheral", None)
            if per is not None and not per.canSendWriteWithoutResponse():
                await asyncio.sleep(0.001)
                continue
        await client.write_gatt_char(NUS_RX, pat(PAT_A, sent[0], chunk), response=False)
        sent[0] += chunk


def usb_sender(ser, chunk, rate, duration, sent):
    t0 = time.monotonic()
    end = t0 + duration
    while time.monotonic() < end:
        if rate:
            ahead = sent[0] - rate * (time.monotonic() - t0)
            if ahead > 0:
                time.sleep(min(ahead / rate, 0.05))
                continue
        sent[0] += ser.write(pat(PAT_B, sent[0], chunk))


def usb_reader(ser, chk, stop):
    while not stop.is_set():
        d = ser.read(65536)
        if d:
            chk.feed(d)


async def run(client, ser, rate_a, rate_b, chunk_ble, chunk_usb, duration, drain):
    a, b = Checker(PAT_A), Checker(PAT_B)
    client._nus_cb = b.feed
    sa, sb = [0], [0]
    stop = threading.Event()
    rd = threading.Thread(target=usb_reader, args=(ser, a, stop), daemon=True)
    rd.start()
    loop = asyncio.get_running_loop()
    t0 = time.monotonic()
    tasks = []
    if rate_a is not None:
        tasks.append(ble_sender(client, chunk_ble, rate_a, duration, sa))
    if rate_b is not None:
        tasks.append(loop.run_in_executor(None, usb_sender, ser, chunk_usb, rate_b, duration, sb))
    await asyncio.gather(*tasks)
    t_send = time.monotonic() - t0
    # let in-flight data arrive
    last = (-1, -1)
    while True:
        await asyncio.sleep(drain)
        cur = (a.received, b.received)
        if cur == last:
            break
        last = cur
    stop.set()
    rd.join()
    client._nus_cb = None
    return t_send, (sa[0], a), (sb[0], b)


def fmt(name, rate, t, sent, chk):
    lost = sent - chk.received
    s = (f"  {name:9s}: target {'max' if not rate else f'{rate / 1024:.0f} KB/s':>9}  sent {sent / t / 1024:6.1f} KB/s"
         f"  recv {chk.received / t / 1024:6.1f} KB/s  lost {lost:7d} B")
    if chk.mismatch is not None:
        s += f"  CORRUPT at {chk.mismatch}"
    ok = lost == 0 and chk.mismatch is None
    return s, ok


async def main():
    ap = argparse.ArgumentParser()
    port = ap.add_mutually_exclusive_group(required=True)
    port.add_argument("--usb", help="dongle USB CDC port, e.g. /dev/cu.usbmodemXXXX")
    port.add_argument("--uart", help="USB-UART adapter wired to the dongle UART0, e.g. /dev/cu.usbserial-XXXX")
    port.add_argument("--loopback", action="store_true",
                      help="round trip through usb_echo.py running where the dongle's USB is plugged in")
    ap.add_argument("--baud", type=int, default=115200, help="UART baud rate with --uart (8N1)")
    ap.add_argument("--duration", type=float, default=15.0)
    ap.add_argument("--rates", default="0", help="KB/s per direction, comma list; 0 = max")
    ap.add_argument("--mode", default="both", choices=["both", "a", "b"],
                    help="a = BLE->serial only, b = serial->BLE only")
    ap.add_argument("--usb-chunk", type=int, default=512, help="serial write size")
    ap.add_argument("--usb-rate", type=float, default=None,
                    help="KB/s serial->BLE in both mode, 0 = max (default: same as --rates)")
    ap.add_argument("--no-flow", action="store_true", help="ignore canSendWriteWithoutResponse")
    args = ap.parse_args()
    global FLOW
    FLOW = not args.no_flow

    dev = await BleakScanner.find_device_by_filter(
        lambda d, a: (d.name or "").startswith("Remote Input") or NUS_SERVICE in a.service_uuids, timeout=15)
    if not dev:
        print("Dongle not found")
        return 2
    async with BleakClient(dev) as client:
        client._nus_cb = None
        chunk = client.services.get_characteristic(NUS_RX).max_write_without_response_size
        await client.start_notify(NUS_TX, lambda _s, d: client._nus_cb and client._nus_cb(d))
        name = "USB" if args.usb else "UART" if args.uart else "echo"
        baud = 115200
        if args.uart:
            baud = args.baud
            await client.write_gatt_char(EXT_STREAM, b"Hardware", response=True)
            await client.write_gatt_char(EXT_PARAMS, f"{baud},8,N,1".encode(), response=True)
            params = (await client.read_gatt_char(EXT_PARAMS)).decode()
            print(f"Stream Hardware, params {params}", flush=True)
        print(f"Connected {dev.name}, MTU {client.mtu_size}, BLE write chunk {chunk}, "
              f"{name} chunk {args.usb_chunk}, {args.duration:.0f} s per run", flush=True)
        try:
            if args.loopback:
                await loopback_runs(client, args, chunk)
            else:
                await stream_runs(client, args, name, baud, chunk)
        finally:
            if args.uart:
                await client.write_gatt_char(EXT_PARAMS, b"115200,8,N,1", response=True)
                await client.write_gatt_char(EXT_STREAM, b"USB", response=True)
                print("\nRestored stream USB, 115200,8,N,1", flush=True)
    return 0


async def loopback_runs(client, args, chunk):
    for r in [float(x) * 1024 for x in args.rates.split(",")]:
        back = Checker(PAT_A)
        client._nus_cb = back.feed
        sent = [0]
        t0 = time.monotonic()
        await ble_sender(client, chunk, r, args.duration, sent)
        t = time.monotonic() - t0
        last = -1
        while back.received != last:
            last = back.received
            await asyncio.sleep(1.5)
        client._nus_cb = None
        print(f"\n=== {'max' if not r else f'{r / 1024:.0f} KB/s'} loopback (each direction)", flush=True)
        print(fmt("round trip", r, t, sent[0], back)[0], flush=True)
        await asyncio.sleep(1.0)


async def stream_runs(client, args, name, baud, chunk):
        with serial.Serial(args.usb or args.uart, baud, timeout=0.05, write_timeout=2) as ser:
            await asyncio.sleep(0.3)
            ser.reset_input_buffer()
            for r in [float(x) * 1024 for x in args.rates.split(",")]:
                ra = r if args.mode in ("both", "a") else None
                rb = r if args.mode in ("both", "b") else None
                if args.mode == "both" and args.usb_rate is not None:
                    rb = args.usb_rate * 1024
                t, (sa, a), (sb, b) = await run(client, ser, ra, rb, chunk, args.usb_chunk, args.duration, 1.0)
                print(f"\n=== {'max' if not r else f'{r / 1024:.0f} KB/s'} {args.mode}", flush=True)
                if ra is not None:
                    print(fmt(f"BLE->{name}", ra, t, sa, a)[0], flush=True)
                if rb is not None:
                    print(fmt(f"{name}->BLE", rb, t, sb, b)[0], flush=True)
                await asyncio.sleep(1.0)
                ser.reset_input_buffer()


if __name__ == "__main__":
    sys.exit(asyncio.run(main()))
