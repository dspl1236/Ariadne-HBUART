#!/usr/bin/env python3
"""Log the PCM console (read-only) through the bridge for N seconds.

    python3 capture.py 1200 boot.log --port /dev/ttyUSB0

Opens the port with DTR/RTS low. Note: opening still resets most ESP32 boards,
so the bridge comes back at 57600 (the PCM 3.1 default).
"""
import argparse
import time

import serial

ap = argparse.ArgumentParser()
ap.add_argument("seconds", type=float)
ap.add_argument("out")
ap.add_argument("--port", default="/dev/ttyUSB0")
ap.add_argument("--usb-baud", type=int, default=921600)
a = ap.parse_args()

s = serial.Serial()
s.port = a.port
s.baudrate = a.usb_baud
s.timeout = 0.5
s.dtr = False
s.rts = False
s.open()
time.sleep(2.5)
s.write(b"~5")
end = time.time() + a.seconds
with open(a.out, "ab", buffering=0) as f:
    while time.time() < end:
        d = s.read(4096)
        if d:
            f.write(d)
