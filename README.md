<p align="center">
  <img src="docs/brand/banner.png" alt="Ariadne-HBUART" width="640">
</p>

<p align="center"><i>Ariadne gave Theseus a thread to find his way out of the labyrinth.</i><br>
<b>This is a serial thread out of a Harman Becker head unit that won't boot.</b></p>

<p align="center">
  <img alt="status" src="https://img.shields.io/badge/status-tested%20on%20PCM%203.1-d4af37">
  <img alt="bridge" src="https://img.shields.io/badge/bridge-ESP32-b8822e">
  <img alt="units" src="https://img.shields.io/badge/units-PCM%203.1%20%C2%B7%20MMI%203G%2F3G%2B-e3a35f">
  <img alt="host" src="https://img.shields.io/badge/host-python%203-7c8aa0">
</p>

---

Console access to Harman Becker SH7785 / QNX 6.3 head units through their debug UART,
using a cheap ESP32 board. It was built and tested on the Porsche PCM 3.1. The Audi MMI
3G/3G+ uses the same platform and edge-connector pinout, at 115200 (`~1`). Includes a tool that pulls the unit's 64 MB NOR
flash over that console. That's useful for units with no working network or USB.

- **`firmware/uart_bridge/`**: an ESP32 sketch. It passes the PCM's console
  through to USB, can switch speed on the fly, and holds RX low to get the IPL `=>` prompt.
  Wiring guide: [`WIRING.md`](firmware/uart_bridge/WIRING.md).
- **`pcm/fdump.c`**: a 4.8 KB QNX SH4 program. It reads N bytes of a device at an
  offset and sends them framed with a CRC32. It's built without the QNX SDK.
- **`host/norpull.py`**: a throttled, resumable flash puller. It types `fdump` into the
  PCM's RAM disk, reads the flash in CRC-checked chunks, and recovers from PCM resets
  and bridge hangs.
- **`host/join_chunks.py`** joins the chunks into one image.
- **`host/capture.py`** is a read-only console logger.

Everything on the PCM side is **read-only**. `fdump` lives in `/dev/shmem` (RAM) and is
gone after a reboot; nothing is written to flash or to the disk.

## Hardware

Any classic ESP32 dev board (tested: ESP32 rev 3.1, CP2102 USB) and two 1 kΩ resistors.
The PCM's UART is 3.3 V, 57600 8N1, on the 10-pad gold edge connector on the main board:

| PCM pad | Signal | ESP32 |
|---|---|---|
| LS pin 10 | GND | GND |
| LS pin 5 | PCM TX | 1 kΩ → GPIO16 (RX) |
| BS pin 5 | PCM RX | 1 kΩ ← GPIO17 (TX) |

LS is the solder side and BS the component side. Pin 5 is the 6th finger counting from GND
(10, 9, 8, 7, 6, 5). **Never connect the board's 3V3/5V to the PCM.** The full wiring guide, with
diagrams and a photo, is [`WIRING.md`](firmware/uart_bridge/WIRING.md). The pinout comes from the community
repair threads (Rennlist, and the Audi MMI 3G recovery guides, which use the same platform).

## Flashing the bridge

Arduino IDE or `arduino-cli` with the esp32 core (tested with 4.0.0 and 3.3.10), board "ESP32 Dev Module".
If auto-reset into the bootloader fails, hold **BOOT**, tap **EN**, and keep holding BOOT
for about 2 s. With esptool, the classic ESP32's bootloader goes at **0x1000**, not 0x0:

```
esptool --port /dev/ttyUSB0 --before no-reset write-flash \
  0x1000 uart_bridge.ino.bootloader.bin 0x8000 uart_bridge.ino.partitions.bin \
  0xe000 boot_app0.bin 0x10000 uart_bridge.ino.bin
```

## Using the console

Open the bridge's USB port at **921600** (the USB side is always 921600; the PCM side is set
with `~` commands). Type `~s` for the state. Commands:

- `~5`, `~1`, `~2`, `~4`, `~9` set the PCM side to 57600, 115200, 230400, 460800 or 921600;
- `~h` / `~r` hold or release RX. For the IPL `=>` prompt: `~h`, switch the PCM off and on,
  wait about 3 s, `~r`, then press Enter;
- `~~` sends a literal `~`.

To speed up the console, switch the PCM first and then the bridge:
`stty baud=115200 < /dev/ser1`, then `~1`. A PCM reboot returns it to 57600.

## Pulling the NOR flash

```
cd pcm && ./build_fdump.sh /path/to/PCM-Forge/tools/sh4-toolchain   # or use the prebuilt pcm/fdump
cd ../host && pip install pyserial
python3 norpull.py --port /dev/ttyUSB0 --out ./nor_dump
python3 join_chunks.py ./nor_dump nor.bin
```

About 7 KB/s at 115200, so 64 MB takes about 2.5 h. It's resumable: run it again and it
skips the chunks it already has. **The dump contains the unit's VIN and keys; keep it private.**

## Gotchas this works around

- **Watchdog:** about 10 s of continuous console output reset a unit. Hence the small
  chunks, the pause per 4 KB, and the gap between chunks.
- **The bench fan may never run.** Keep a desk fan on the unit during long sessions.
- **XON/XOFF:** the console has software flow control on. A stray `^S` (for example
  garbage at the wrong baud) silently pauses all output, and sending `^Q` resumes it.
  The puller turns flow control off (`stty -isflow -osflow`).
- **`^D` logs the shell out:** the puller sets `set -o ignoreeof` first.
- **Binary output:** `stty -opost` stops the LF → CRLF translation.
- **Other processes print to the console** at random moments. The CRC and length
  checks catch it and the chunk is read again.
- **The unit has no dd, cksum, md5, head, base64 or uudecode,** only `cat`, `stty` and
  ksh. fdump is uploaded as octal escapes and decoded with ksh's `print`.
- **Bridge firmware:** don't enlarge the ESP32 USB TX buffer (`Serial.setTxBufferSize`).
  A 16 KB buffer replayed stale bytes and then hung the bridge mid-transfer.
- **Opening the port resets most ESP32 boards** (DTR/RTS), so the bridge restarts at 57600.

## Credits

Pinout and IPL trick: the Rennlist PCM 3.1 repair thread and the Audi MMI 3G recovery
guides. The SH4 build without the QNX SDK uses the PCM-Forge toolchain.
