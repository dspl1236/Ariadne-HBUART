#!/usr/bin/env python3
"""Throttled, resumable pull of a PCM 3.1 NOR flash (/dev/fs0) over the debug UART.

Talks to the PCM's root shell through the ESP32 bridge (firmware/uart_bridge).
Read-only on the PCM: it types the small `fdump` reader into the PCM's RAM disk
(/dev/shmem, nothing is written to flash) and reads the flash in CRC-checked chunks.

It survives PCM resets and bridge hangs: it finds the console again, re-uploads
fdump if the RAM disk was wiped, and resumes from the last good chunk. Chunks are
saved as c_<offset>.bin; run join_chunks.py afterwards to build one image.

Example:
    python3 norpull.py --port /dev/ttyUSB0 --out ./nor_dump --tool ../pcm/fdump

Why throttled: continuous console output for ~10 s or more has watchdog-reset
PCM 3.1 units. Small chunks with pauses keep it alive (about 7 KB/s at 115200,
so ~2.5 h for 64 MB). Keep a fan on a bench unit: the PCM's own fan may not run
on the bench.
"""
import argparse
import os
import re
import sys
import time
import zlib

import serial

BS = bytes([0x5C])      # backslash
XON = bytes([0x11])
EOT = bytes([0x04])
CR = bytes([0x0D])
LF = bytes([0x0A])

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("--port", default="/dev/ttyUSB0", help="bridge serial port (COM5 on Windows)")
ap.add_argument("--usb-baud", type=int, default=921600, help="bridge USB_BAUD (firmware default 921600)")
ap.add_argument("--out", default="nor_dump", help="folder for chunks and logs")
ap.add_argument("--tool", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "pcm", "fdump"),
                help="the built fdump binary (pcm/build_fdump.sh)")
ap.add_argument("--dev", default="/dev/fs0", help="device to read on the PCM")
ap.add_argument("--total", type=lambda x: int(x, 0), default=0x4000000, help="bytes to read (64 MB)")
ap.add_argument("--chunk", type=lambda x: int(x, 0), default=0x8000, help="bytes per chunk (32 KB)")
ap.add_argument("--pause-ms", type=int, default=150, help="fdump pause per 4 KB sent")
ap.add_argument("--gap", type=float, default=1.0, help="seconds between chunks")
ap.add_argument("--no-115200", action="store_true", help="stay at 57600 (half speed)")
args = ap.parse_args()

os.makedirs(args.out, exist_ok=True)
raw = open(os.path.join(args.out, "console_raw.log"), "ab", buffering=0)
logf = open(os.path.join(args.out, "progress.log"), "a", buffering=1)


def log(*a):
    m = time.strftime("%H:%M:%S ") + " ".join(str(x) for x in a)
    print(m, flush=True)
    logf.write(m + "\n")


s = None


def reopen():
    """(re)open the port; opening resets the ESP32, which comes back at 57600"""
    global s
    if s is not None:
        try:
            s.close()
        except Exception:
            pass
        time.sleep(0.5)
    s = serial.Serial()
    s.port = args.port
    s.baudrate = args.usb_baud
    s.timeout = 0.05
    s.dtr = False
    s.rts = False
    s.open()
    time.sleep(3.0)
    raw.write(s.read(1 << 20))


def rd(t):
    b = b""
    end = time.time() + t
    while time.time() < end:
        d = s.read(1 << 16)
        if d:
            raw.write(d)
            b += d
    return b


def cmd(c, t=10):
    s.reset_input_buffer()
    s.write(c.encode() + CR)
    b = b""
    end = time.time() + t
    while time.time() < end:
        d = s.read(1 << 16)
        if d:
            raw.write(d)
            b += d
        if b.rstrip().endswith(b"/ >"):
            break
    return b


def bridge(code):
    for _ in range(3):
        s.write(b"~" + code)
        r = rd(1.0)
        if b"[bridge] RELEASED, baud" in r:
            return True
        log("bridge did not answer ~%s -> resetting bridge" % code.decode())
        reopen()
    return False


def prompt():
    s.write(XON)        # in case stray bytes paused the console (XOFF)
    rd(0.3)
    for _ in range(3):
        if cmd("", 2).rstrip().endswith(b"/ >"):
            return True
    return False


def find_console():
    # 57600 first: that is where the PCM always comes back after a reset
    for code, baud in ((b"5", 57600), (b"1", 115200)):
        if not bridge(code):
            continue
        if prompt():
            return baud
    return None


def tool_ok():
    return b"usage: fdump" in cmd("/dev/shmem/fdump", 5)


def upload():
    """type fdump in as octal escapes; the PCM has no base64/uudecode/dd"""
    data = open(args.tool, "rb").read()
    cmd("rm -f /dev/shmem/fdump /dev/shmem/fdump.oct", 4)
    s.reset_input_buffer()
    s.write(b"cat > /dev/shmem/fdump.oct" + CR)
    time.sleep(0.5)
    for i in range(0, len(data), 40):
        line = b"".join(BS + b"0" + ("%03o" % x).encode() for x in data[i:i + 40])
        s.write(line + CR)
        rd(0.12)
    rd(0.5)
    s.write(EOT)
    rd(1.5)
    cmd('while read -r l; do print -n "$l"; done < /dev/shmem/fdump.oct > /dev/shmem/fdump; '
        'chmod +x /dev/shmem/fdump; rm /dev/shmem/fdump.oct; echo DECODED', 90)
    rd(1)
    r = cmd("ls -l /dev/shmem/fdump", 4)
    size = re.search(rb" (\d+) [A-Z][a-z]{2} ", r)
    log("uploaded fdump, size on PCM:", size.group(1).decode() if size else "?", "(expect %d)" % len(data))


def setup():
    """prompt, safe shell/tty state, 115200, fdump present and runnable, raw output"""
    while True:
        baud = find_console()
        if baud is None:
            log("no prompt at 57600 or 115200 -- PCM booting/resetting? waiting 30 s")
            rd(30)
            continue
        # ignoreeof: a stray ^D must not log the console shell out
        # -isflow -osflow: a stray ^S must not pause the console
        cmd("set -o ignoreeof; set +o emacs; set +o gmacs; stty -isflow -osflow +opost < /dev/ser1", 4)
        if baud == 57600 and not args.no_115200:
            s.write(b"stty baud=115200 < /dev/ser1" + CR)
            rd(0.6)
            if not bridge(b"1") or not prompt():
                log("115200 switch failed, retrying")
                continue
        if not tool_ok():
            log("fdump not present/runnable (PCM reset?) -> uploading")
            upload()
            if not tool_ok():
                log("fdump still not runnable after upload, retrying")
                continue
        cmd("stty -opost < /dev/ser1", 4)   # binary-safe: no LF -> CRLF
        return


PAT = re.compile(LF + rb"@@CRC ([0-9a-f]{8}) ([0-9a-f]{8})" + LF)


def pull(off, ln):
    s.reset_input_buffer()
    s.write(("/dev/shmem/fdump %s 0x%x 0x%x %d" % (args.dev, off, ln, args.pause_ms)).encode() + CR)
    b = b""
    t0 = time.time()
    limit = ln / 4500.0 + (ln / 4096.0) * args.pause_ms / 1000.0 + 15
    while time.time() - t0 < limit:
        d = s.read(1 << 16)
        if d:
            raw.write(d)
            b += d
        if PAT.search(b) or b"@@ERR" in b:
            break
    hdr = ("@@FD %08x %08x" % (off, ln)).encode() + LF
    i = b.find(hdr)
    m = PAT.search(b)
    if i < 0 or not m:
        return None, "no frame (%d bytes, %s)" % (len(b), "ERR" if b"@@ERR" in b else "timeout")
    data = b[i + len(hdr):m.start()]
    crc, n = int(m.group(1), 16), int(m.group(2), 16)
    if n != ln or len(data) != ln:
        # usually another process printed to the console mid-chunk; retry
        return None, "length got %d, tool says %d, want %d" % (len(data), n, ln)
    if zlib.crc32(data) & 0xFFFFFFFF != crc:
        return None, "crc mismatch"
    return data, "ok %.1fs" % (time.time() - t0)


def main():
    reopen()
    setup()
    off = 0
    t_start = time.time()
    got = 0
    while off < args.total:
        fn = os.path.join(args.out, "c_%08x.bin" % off)
        ln = min(args.chunk, args.total - off)
        if os.path.exists(fn) and os.path.getsize(fn) == ln:
            off += args.chunk
            continue
        for attempt in range(8):
            data, why = pull(off, ln)
            if data is not None:
                open(fn, "wb").write(data)
                got += ln
                rate = got / max(1.0, time.time() - t_start)
                left = (args.total - off - ln) / max(1.0, rate)
                log("0x%08x %s  %.1f KB/s  ~%.0f min left" % (off, why, rate / 1024, left / 60))
                break
            log("0x%08x attempt %d failed: %s" % (off, attempt + 1, why))
            rd(3)
            setup()
        else:
            log("giving up at 0x%08x" % off)
            sys.exit(1)
        off += args.chunk
        time.sleep(args.gap)
    log("DONE")


if __name__ == "__main__":
    main()
