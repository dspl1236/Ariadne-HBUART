# Wiring the bridge

An ESP32 dev board becomes a 3.3 V serial console for the PCM: three wires to the PCM's edge
fingers, and USB to your PC. The sketch is [`uart_bridge.ino`](uart_bridge.ino).

<p align="center">
  <img src="img/wires.jpg" alt="Three wires soldered to the PCM's edge fingers" width="360"><br>
  <sub>A PCM 3.1 with the three wires on: black to LS 10 (GND), blue to LS 5 (TX), and yellow
  round the back to BS 5 (RX).</sub>
</p>

## Parts

| Part | Notes |
|---|---|
| ESP32 dev board (classic ESP32-WROOM DevKit) | Any board with GPIO16 and GPIO17 broken out. Tested: ESP32 rev 3.1 with a CP2102 USB chip. |
| 2 × 1 kΩ resistors | In series with the two signal wires. They limit the current if a finger is misidentified. |
| Thin wire (30 AWG) or a 2×10 card-edge socket | For the three edge fingers. Measure the pitch first if you want a socket. |
| Multimeter | To find GND and confirm TX before soldering. |

## Edge connector (gold fingers)

![Edge connector pinout: LS 5 is PCM TX, LS 10 is GND, BS 5 is PCM RX](img/edge-connector.svg)

## Wiring diagram

![The PCM's edge fingers to the ESP32 through 1 kΩ resistors, and the ESP32 to the PC over USB](img/wiring.svg)

| From | To | Notes |
|---|---|---|
| PCM **LS 5** (TX) | 1 kΩ → ESP32 **GPIO16** | The PCM's output. Wire this first and just listen. |
| PCM **BS 5** (RX) | 1 kΩ → ESP32 **GPIO17** | The sketch holds it low for the IPL (`~h`) and uses it as the UART's TX otherwise. |
| PCM **LS 10** (GND) | ESP32 **GND** | Common ground. |
| Nothing | ESP32 **3V3** and **5V** | Leave them unconnected. The ESP32 is powered from USB only. |

## First light, step by step

1. Flash `uart_bridge.ino` to the ESP32 (Arduino IDE or arduino-cli, board "ESP32 Dev Module").
2. PCM off. Find **LS 10 = GND** with the continuity tester (it beeps to the chassis). Count to
   **LS 5**: the 6th finger from GND.
3. PCM on. Measure LS 5 against GND: about 3.3 V, flickering during boot. If not, recount before
   soldering.
4. Solder GND and LS 5 only. Connect LS 5 through a 1 kΩ to GPIO16, and GND to GND.
5. Plug the ESP32 into the PC **before** powering the PCM. Open a terminal (PuTTY or similar) on
   the ESP32's COM port at **921600**. The bridge prints `[bridge] PCM UART bridge ready` when it
   starts.
6. Switch the PCM on. You should see boot text. If it's garbage, type `~1` for 115200, the Audi
   MMI 3G speed.
7. Add the BS 5 wire (through a 1 kΩ to GPIO17). Press Enter and the PCM should answer.
8. For the IPL `=>` prompt: type `~h` to hold RX low, switch the PCM off and on, wait about 3 s,
   type `~r` and press Enter. Don't switch the PCM off while it's updating or flashing.
9. At `=>` run the read-only commands `version`, `hwconf` and `scan`, and save the output.

## Sketch commands

Type `~` and then the letter. Everything else you type goes to the PCM.

| Type | Does |
|---|---|
| `~h` / `~r` | Hold the PCM's RX low / release it back to the UART |
| `~s` | Show the state (held or released, and the speed) |
| `~5` / `~1` | PCM side at 57600 (PCM 3.1, the default) / 115200 (Audi MMI 3G) |
| `~2` / `~4` / `~9` | 230400 / 460800 / 921600, after switching the PCM side with `stty` |
| `~~` | Send a literal `~` |

## Sources

- Rennlist, "PCM3.1 reboot problem repair attempt" (umlautian, Aug 2025): LS 5 TX, BS 5 RX,
  LS 10 GND, 57600, RX switched to GND at power-on.
- Keldo Gliana, "Recovering a dead MMI 3G and 3G Plus" (2015), plus the Walawa75 and Russian MMI 3G
  guides: the same connector and pinout (they call BS the top side). The IPL only stops when RxD is
  at GND at power-up.
- WillCoder, PCM_31_AUX-BT `SERIAL_LOOP.md`: 57600 8N1 root shell on a bench PCM.
