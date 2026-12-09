// PCM 3.1 debug-UART bridge + bench power relay, for an ESP32 (or a Teensy).
// Both are 3.3 V boards, like the PCM's UART. Wiring guide: WIRING.html next to this file.
//
// Wiring (PCM edge connector = the gold finger strip; LS = solder side, BS = component side):
//   PCM LS pin 10 (GND)    ---- board GND
//   PCM LS pin 5  (PCM TX) -[1k]-> board RX pin   (ESP32: GPIO16, Teensy: pin 0)
//   PCM BS pin 5  (PCM RX) <-[1k]- board TX pin   (ESP32: GPIO17, Teensy: pin 1)
//   Relay module IN        <- RELAY_PIN           (ESP32: GPIO25, Teensy: pin 2)
//   Never connect the board's 3V3/5V/VIN to the PCM.
//   Pin 5 is the 6th finger counting from GND (10,9,8,7,6,5). Confirm TX with a meter
//   (about 3.3 V idle, flickering during boot) before wiring RX.
//
// Relay: wire the PCM's +12 V feed through the relay's COM and NC contacts. Then the PCM
// is powered whenever the relay is NOT energized, so with the ESP32 unplugged or reset the
// bench works exactly as before. "Power off" = energize the relay.
//
// Open the board's USB port in a terminal (PuTTY etc.) at any baud. Keys typed in the
// terminal go to the PCM, except these commands (type ~ then the letter):
//   ~i  IPL: hold RX low, power-cycle the PCM, release, press Enter -> "=>" prompt
//   ~h  HOLD: drive the PCM's RX line LOW (the old guides' "switch to GND")
//   ~r  RELEASE: hand the line back to the UART
//   ~c  power-cycle the PCM (off POWER_OFF_MS, then on); normal boot
//   ~f  PCM power OFF        ~o  PCM power ON
//   ~s  show the state
//   ~5  PCM baud 57600 (default: PCM 3.1)   ~1  115200 (Audi MMI 3G)
//   ~2  230400   ~4  460800   ~9  921600   (after the PCM side is switched with stty)
// The USB side runs at USB_BAUD (921600), so open the terminal at 921600.
//   ~~  send a literal ~
// NEVER cut power (~c, ~f, ~i) while the PCM is updating or flashing.

#if defined(ARDUINO_ARCH_ESP32)
  #define PCM Serial2
  const int PIN_RX = 16, PIN_TX = 17, RELAY_PIN = 25;
#else  // Teensy 3.x / 4.x
  #define PCM Serial1
  const int PIN_RX = 0, PIN_TX = 1, RELAY_PIN = 2;
#endif

// Relay module trigger: true for a HIGH-level trigger module (recommended, or set its
// H/L jumper to H), false for a LOW-level (active-low) module.
const bool RELAY_ACTIVE_HIGH = true;
const unsigned long POWER_OFF_MS = 3000;   // how long the PCM stays unpowered in a cycle
const unsigned long IPL_HOLD_MS  = 2500;   // RX stays low this long after power returns

static long baud = 57600;
const long USB_BAUD = 921600;
static bool held = false;
static bool tilde = false;
static bool pcmPowered = true;

static void pcmBegin() {
#if defined(ARDUINO_ARCH_ESP32)
  PCM.setRxBufferSize(16384);
  PCM.begin(baud, SERIAL_8N1, PIN_RX, PIN_TX);
#else
  PCM.begin(baud, SERIAL_8N1);
#endif
}

static void relayEnergize(bool on) {
  digitalWrite(RELAY_PIN, (on == RELAY_ACTIVE_HIGH) ? HIGH : LOW);
}

static void setPower(bool on) {
  pcmPowered = on;
  relayEnergize(!on);   // NC wiring: energized relay = PCM off
  Serial.println(on ? "\r\n[bridge] PCM power ON" : "\r\n[bridge] PCM power OFF");
}

static void showState() {
  Serial.print("\r\n[bridge] ");
  Serial.print(held ? "HOLD (PCM RX low)" : "RELEASED");
  Serial.print(", baud ");
  Serial.print(baud);
  Serial.println(pcmPowered ? ", PCM power ON" : ", PCM power OFF");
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
  Serial.println("\r\n[bridge] HOLD: PCM RX driven LOW");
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

static void powerCycle() {
  setPower(false);
  delay(POWER_OFF_MS);
  setPower(true);
}

static void iplSequence() {
  Serial.println("\r\n[bridge] IPL sequence: hold RX low, power-cycle, release");
  hold();
  powerCycle();
  delay(IPL_HOLD_MS);
  release();
  delay(200);
  PCM.write('\r');
  Serial.println("[bridge] sent Enter; the IPL '=>' prompt should follow. If not, try ~i again or ~1.");
}

void setup() {
  // Relay first: keep the PCM powered (relay released) from the earliest moment.
  pinMode(RELAY_PIN, OUTPUT);
  relayEnergize(false);
#if defined(ARDUINO_ARCH_ESP32)
  // no Serial.setTxBufferSize: a 16 KB USB TX buffer replayed old bytes and hung the bridge (12-09)
  Serial.setRxBufferSize(4096);
#endif
  Serial.begin(USB_BAUD);
  pcmBegin();
  unsigned long t0 = millis();
  while (!Serial && millis() - t0 < 3000) {}
  Serial.println("\r\n[bridge] PCM UART bridge ready, 57600 8N1, PCM power ON.");
  Serial.println("[bridge] ~i IPL, ~h hold, ~r release, ~c cycle, ~f off, ~o on, ~s state, ~5/~1/~2/~4/~9 baud, ~~ literal ~");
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
        case 'i': case 'I': iplSequence(); continue;
        case 'h': case 'H': hold(); continue;
        case 'r': case 'R': release(); continue;
        case 'c': case 'C': powerCycle(); continue;
        case 'f': case 'F': setPower(false); continue;
        case 'o': case 'O': setPower(true); continue;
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
