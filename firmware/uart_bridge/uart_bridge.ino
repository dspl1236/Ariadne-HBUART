// PCM 3.1 debug-UART bridge for an ESP32.
// The ESP32 is a 3.3 V board, like the PCM's UART. Wiring guide: WIRING.md next to this file.
//
// Wiring (PCM edge connector = the gold finger strip; LS = solder side, BS = component side):
//   PCM LS pin 10 (GND)    ---- board GND
//   PCM LS pin 5  (PCM TX) -[1k]-> ESP32 GPIO16
//   PCM BS pin 5  (PCM RX) <-[1k]- ESP32 GPIO17
//   Never connect the board's 3V3/5V/VIN to the PCM.
//   Pin 5 is the 6th finger counting from GND (10,9,8,7,6,5). Confirm TX with a meter
//   (about 3.3 V idle, flickering during boot) before wiring RX.
//
// Open the board's USB port in a terminal (PuTTY etc.) at 921600. Keys typed in the
// terminal go to the PCM, except these commands (type ~ then the letter):
//   ~h  HOLD: drive the PCM's RX line LOW (the old guides' "switch to GND")
//   ~r  RELEASE: hand the line back to the UART
//   IPL "=>" prompt: ~h, switch the PCM off and on, wait about 3 s, ~r, then press Enter.
//   ~s  show the state
//   ~5  PCM baud 57600 (default: PCM 3.1)   ~1  115200 (Audi MMI 3G)
//   ~2  230400   ~4  460800   ~9  921600   (after the PCM side is switched with stty)
// The USB side runs at USB_BAUD (921600), so open the terminal at 921600.
//   ~~  send a literal ~
// NEVER switch the PCM off while it is updating or flashing.

#if defined(ARDUINO_ARCH_ESP32)
  #define PCM Serial2
  const int PIN_RX = 16, PIN_TX = 17;
#else  // Teensy 3.x / 4.x: untested
  #define PCM Serial1
  const int PIN_RX = 0, PIN_TX = 1;
#endif

static long baud = 57600;
const long USB_BAUD = 921600;
static bool held = false;
static bool tilde = false;

static void pcmBegin() {
#if defined(ARDUINO_ARCH_ESP32)
  PCM.setRxBufferSize(16384);
  PCM.begin(baud, SERIAL_8N1, PIN_RX, PIN_TX);
#else
  PCM.begin(baud, SERIAL_8N1);
#endif
}

static void showState() {
  Serial.print("\r\n[bridge] ");
  Serial.print(held ? "HOLD (PCM RX low)" : "RELEASED");
  Serial.print(", baud ");
  Serial.println(baud);
}

static void hold() {
  if (!held) {
    PCM.flush();
    PCM.end();
  }
  pinMode(PIN_TX, OUTPUT);
  digitalWrite(PIN_TX, LOW);
  pinMode(PIN_RX, INPUT);
  held = true;
  Serial.println("\r\n[bridge] HOLD: PCM RX driven LOW. For the IPL: switch the PCM off and on, wait 3 s, ~r, Enter.");
}

static void release() {
  pinMode(PIN_TX, INPUT);
  pcmBegin();
  held = false;
  Serial.println("\r\n[bridge] RELEASED: UART connected");
}

static void setBaud(long b) {
  baud = b;
  if (!held) {
    PCM.flush();
    PCM.end();
    pcmBegin();
  }
  showState();
}

void setup() {
#if defined(ARDUINO_ARCH_ESP32)
  // no Serial.setTxBufferSize: a 16 KB USB TX buffer replayed old bytes and hung the bridge (12-09)
  Serial.setRxBufferSize(4096);
#endif
  Serial.begin(USB_BAUD);
  pcmBegin();
  unsigned long t0 = millis();
  while (!Serial && millis() - t0 < 3000) {}
  Serial.println("\r\n[bridge] PCM UART bridge ready, 57600 8N1.");
  Serial.println("[bridge] ~h hold, ~r release, ~s state, ~5/~1/~2/~4/~9 baud, ~~ literal ~");
}

void loop() {
  // PCM -> USB
  if (!held) {
    static uint8_t buf[1024];
    int n;
    while ((n = PCM.available()) > 0) {
      if (n > (int)sizeof(buf)) n = sizeof(buf);
      n = PCM.readBytes(buf, n);
      Serial.write(buf, n);
    }
  }
  // USB -> PCM, with ~ commands
  while (Serial.available()) {
    int c = Serial.read();
    if (tilde) {
      tilde = false;
      switch (c) {
        case 'h': case 'H': hold(); continue;
        case 'r': case 'R': release(); continue;
        case 's': case 'S': showState(); continue;
        case '5': setBaud(57600); continue;
        case '1': setBaud(115200); continue;
        case '2': setBaud(230400); continue;
        case '4': setBaud(460800); continue;
        case '9': setBaud(921600); continue;
        case '~': if (!held) PCM.write('~'); continue;
        default:
          if (!held) { PCM.write('~'); PCM.write(c); }
          continue;
      }
    }
    if (c == '~') { tilde = true; continue; }
    if (!held) PCM.write(c);
  }
}
