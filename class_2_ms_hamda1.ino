/* -----------------------------------------------------------
   Two-way traffic lights + IR-triggered pedestrian phase
   - Opposite signals for A and B (no clashes)
   - IR code triggers: both directions RED, then BLUE+WHITE
     flash together for 10s, then system restarts.
   - Fully non-blocking (millis), so timing is clean.

   LIB: IRremote (v3+ recommended)
   Library: Tools > Manage Libraries… > "IRremote" by Armin Joachimsmeyer
   ----------------------------------------------------------- */

#include <IRremote.h>

// ===================== PIN MAP (EDIT TO MATCH YOUR WIRING) =====================
// Traffic A (e.g., the top set in your drawing)
const uint8_t PIN_RED_A    = 2;   // U1_D2
const uint8_t PIN_YEL_A    = 3;   // U1_D3
const uint8_t PIN_GRN_A    = 4;   // U1_D4

// Traffic B (e.g., the bottom set)
const uint8_t PIN_RED_B    = 8;   // choose any free digital pins
const uint8_t PIN_YEL_B    = 9;
const uint8_t PIN_GRN_B    = 10;

// Pedestrian LEDs (blue + white)
const uint8_t PIN_PED_BLUE  = 12;
const uint8_t PIN_PED_WHITE = 13;

// IR Receiver
const uint8_t PIN_IR = 11;        // your schematic shows OUT -> D11

// ===================== TIMINGS (ms) =====================
const unsigned long T_GREEN   = 7000;  // Green time for each direction
const unsigned long T_YELLOW  = 2000;  // Yellow time
const unsigned long T_ALLRED  = 1000;  // Clearance time between directions
const unsigned long T_PED_MS  = 10000; // Pedestrian phase total duration
const unsigned long T_PED_BLINK = 500; // Pedestrian blink interval

// ===================== IR REMOTE CODE =====================
// Replace with the code printed by the Serial Monitor when you press your chosen button.
// Example below is a common "POWER" code for many NEC remotes:
const uint32_t IR_CODE_PED = 0xFFA25D;  // <<< CHANGE THIS

// ===================== STATE MACHINE =====================
enum State {
  A_GREEN__B_RED,
  A_YELLOW__B_RED,
  ALL_RED_A_TO_B,
  B_GREEN__A_RED,
  B_YELLOW__A_RED,
  ALL_RED_B_TO_A,
  PED_PHASE          // both red; ped LEDs flashing
};

State state      = A_GREEN__B_RED;
unsigned long t0 = 0;              // state start time
unsigned long tBlink = 0;          // ped blink timer
bool pedOn = false;

// ===================== HELPERS =====================
inline void setA(bool R, bool Y, bool G) {
  digitalWrite(PIN_RED_A,    R);
  digitalWrite(PIN_YEL_A,    Y);
  digitalWrite(PIN_GRN_A,    G);
}

inline void setB(bool R, bool Y, bool G) {
  digitalWrite(PIN_RED_B,    R);
  digitalWrite(PIN_YEL_B,    Y);
  digitalWrite(PIN_GRN_B,    G);
}

inline void allRed() {
  setA(true,  false, false);
  setB(true,  false, false);
}

inline void pedOff() {
  digitalWrite(PIN_PED_BLUE,  LOW);
  digitalWrite(PIN_PED_WHITE, LOW);
  pedOn = false;
}

// ===================== SETUP =====================
void setup() {
  pinMode(PIN_RED_A, OUTPUT);
  pinMode(PIN_YEL_A, OUTPUT);
  pinMode(PIN_GRN_A, OUTPUT);

  pinMode(PIN_RED_B, OUTPUT);
  pinMode(PIN_YEL_B, OUTPUT);
  pinMode(PIN_GRN_B, OUTPUT);

  pinMode(PIN_PED_BLUE,  OUTPUT);
  pinMode(PIN_PED_WHITE, OUTPUT);

  // Start in a known safe state
  setA(false, false, true);  // A green
  setB(true,  false, false); // B red
  pedOff();
  t0 = millis();

  // IR
  Serial.begin(115200);
  IrReceiver.begin(PIN_IR, ENABLE_LED_FEEDBACK); // IRremote v3+
  Serial.println(F("Traffic controller ready. Press your remote button to get the code."));
}

// ===================== LOOP =====================
void loop() {
  const unsigned long now = millis();

  // -------- IR handling (anytime) --------
  if (IrReceiver.decode()) {
    // For debugging, you can print the value once to discover your code
    uint32_t code = IrReceiver.decodedIRData.decodedRawData;
    Serial.print(F("IR code: 0x"));
    Serial.println(code, HEX);

    // Trigger pedestrian phase only if not already in it
    if (code == IR_CODE_PED && state != PED_PHASE) {
      // Enter pedestrian phase: go to all-red first
      allRed();
      pedOff();
      state = PED_PHASE;
      t0 = now;
      tBlink = now;
    }
    IrReceiver.resume();  // ready for next
  }

  // -------- State machine --------
  switch (state) {
    case A_GREEN__B_RED:
      if (now - t0 >= T_GREEN) {
        setA(false, true,  false);  // A yellow
        setB(true,  false, false);  // B stays red
        state = A_YELLOW__B_RED;
        t0 = now;
      }
      break;

    case A_YELLOW__B_RED:
      if (now - t0 >= T_YELLOW) {
        allRed();
        state = ALL_RED_A_TO_B;
        t0 = now;
      }
      break;

    case ALL_RED_A_TO_B:
      if (now - t0 >= T_ALLRED) {
        setA(true,  false, false);  // A red
        setB(false, false, true );  // B green
        state = B_GREEN__A_RED;
        t0 = now;
      }
      break;

    case B_GREEN__A_RED:
      if (now - t0 >= T_GREEN) {
        setB(false, true,  false);  // B yellow
        setA(true,  false, false);  // A stays red
        state = B_YELLOW__A_RED;
        t0 = now;
      }
      break;

    case B_YELLOW__A_RED:
      if (now - t0 >= T_YELLOW) {
        allRed();
        state = ALL_RED_B_TO_A;
        t0 = now;
      }
      break;

    case ALL_RED_B_TO_A:
      if (now - t0 >= T_ALLRED) {
        setB(true,  false, false);  // B red
        setA(false, false, true );  // A green
        state = A_GREEN__B_RED;
        t0 = now;
      }
      break;

    case PED_PHASE:
      // Blink BLUE+WHITE together for T_PED_MS
      if (now - tBlink >= T_PED_BLINK) {
        pedOn = !pedOn;
        digitalWrite(PIN_PED_BLUE,  pedOn ? HIGH : LOW);
        digitalWrite(PIN_PED_WHITE, pedOn ? HIGH : LOW);
        tBlink = now;
      }
      if (now - t0 >= T_PED_MS) {
        // End pedestrian phase: both off, restart cycle cleanly (A green / B red)
        pedOff();
        setA(false, false, true);  // A green
        setB(true,  false, false); // B red
        state = A_GREEN__B_RED;
        t0 = now;
      }
      break;
  }
}
