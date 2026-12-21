# Test tools

Host-side tools for testing the dongle's Nordic UART Service (NUS) bridge. They talk to
the dongle over BLE directly (via [bleak](https://github.com/hbldh/bleak)), so the Remote
Input App must not be connected at the same time. Developed and tested on macOS.

```bash
python3 -m venv .venv
.venv/bin/pip install -r tools/requirements.txt
```

The dongle's USB CDC port shows up as `/dev/cu.usbmodem…`. The NUS stream must be set
to USB (the default) for the USB tests.

## nus_usb_size_test.py

Correctness across packet sizes, BLE NUS ↔ USB CDC. For each size it runs BLE→USB,
USB→BLE (each packet echoed and verified), then both directions at once, and finishes
with random sizes 1–4096.

```bash
.venv/bin/python tools/nus_usb_size_test.py --usb /dev/cu.usbmodemXXXX
.venv/bin/python tools/nus_usb_size_test.py --usb /dev/cu.usbmodemXXXX --sizes 64,512,4096 --random-duration 0
```

## nus_throughput_test.py

Streaming throughput, BLE NUS ↔ USB CDC. Streams a known byte pattern at a target rate
(KB/s, `0` = as fast as possible) in one or both directions and checks every byte.
BLE writes wait for CoreBluetooth's `canSendWriteWithoutResponse`, like the app does.

```bash
# both directions, unthrottled
.venv/bin/python tools/nus_throughput_test.py --usb /dev/cu.usbmodemXXXX --rates 0
# BLE->USB only (a) / USB->BLE only (b), rate sweep
.venv/bin/python tools/nus_throughput_test.py --usb /dev/cu.usbmodemXXXX --mode a --rates 10,20,30
# BLE->USB at fixed rates while USB->BLE runs unthrottled
.venv/bin/python tools/nus_throughput_test.py --usb /dev/cu.usbmodemXXXX --rates 8,16 --usb-rate 0
```

Reference (Arduino-ESP32 4.0, MTU 515, macOS host), no loss: BLE→USB 29 KB/s,
USB→BLE 30 KB/s, both at once 15 + 15 KB/s.

### Testing from another BLE central (loopback)

To test a central other than the machine the dongle is plugged into (e.g. a Windows PC),
run `usb_echo.py` where the dongle's USB port is, and the throughput test with `--loopback`
on the other machine. Data goes BLE → USB → echo → USB → BLE and is checked byte for byte.

```bash
# machine with the dongle's USB port
.venv/bin/python tools/usb_echo.py --usb /dev/cu.usbmodemXXXX
# BLE central (Windows: py -m pip install -r tools\requirements.txt)
python tools/nus_throughput_test.py --loopback --rates 10,0
```

## nus_uart_baud_test.py

BLE NUS ↔ hardware UART across baud rates and packet sizes. Switches the NUS stream to
Hardware, sets UART params, and exchanges data with a USB-UART adapter wired to the
dongle (adapter RX ← GPIO43 TX, adapter TX → GPIO44 RX, GND). Restores the USB stream
at the end. While the hardware stream is active, the UART0 debug log is off.

The firmware accepts baud rates up to 230400 (`SerialParams::MaxBaudrate`). Throughput tests
(`nus_throughput_test.py --uart PORT --baud N`) at 230400 showed no loss as long as each
direction stays within what the other side can take: BLE→UART at most the line rate, and
UART→BLE within what BLE has left (14 + 14 KB/s both ways, 22 KB/s UART→BLE alone). There is
no flow control on the UART, so excess data is dropped.

```bash
.venv/bin/python tools/nus_uart_baud_test.py --uart /dev/cu.usbserial-XXXX
```

## uart_log.py

Prints the UART0 debug log through a USB-UART adapter, with timestamps.

```bash
.venv/bin/python tools/uart_log.py --port /dev/cu.usbserial-XXXX
```
