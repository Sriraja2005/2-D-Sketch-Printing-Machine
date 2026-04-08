/*
  ================================================================
  Sketch Drawing Machine — Arduino Firmware
  ================================================================
  Hardware:
    • Arduino UNO (or Mega/Nano)
    • CNC Shield v3.x  (GRBL pinout)
    • 2× A4988 / DRV8825 stepper drivers  (X-axis, Y-axis)
    • 1× SG90 / MG90S servo motor  (pen up / pen down)
    • NEMA 17 stepper motors  (or 28BYJ-48 for smaller builds)

  ── HOW THIS WORKS ────────────────────────────────────────────
  This firmware implements a minimal GRBL-compatible subset:
    G0  — rapid move (pen up travel)
    G1  — linear draw move
    G21 — mm mode
    G28 — home (move to 0,0)
    G90 — absolute mode
    M03 — pen down (servo)
    M05 — pen up   (servo)
    G4  — dwell / wait

  The Python host sends one line, we execute it, respond "ok".
  This matches GRBL's line-by-line streaming protocol.

  ── WIRING GUIDE ──────────────────────────────────────────────
  Using CNC Shield on Arduino UNO:
    X STEP  → D2     X DIR  → D5
    Y STEP  → D3     Y DIR  → D6
    ENABLE  → D8     (LOW = enabled)
    SERVO   → D11    (PWM — attach pen servo here)

  Microstepping (set via jumpers on CNC shield):
    Full step (no jumpers)  : 1 step = 1.8°
    1/16 step (all jumpers) : 1 step = 0.1125°
  ================================================================
*/

#include <Servo.h>

// ── Pin Definitions ──────────────────────────────────────────
#define X_STEP_PIN    2
#define X_DIR_PIN     5
#define Y_STEP_PIN    3
#define Y_DIR_PIN     6
#define ENABLE_PIN    8
#define SERVO_PIN     11

// Optional limit switches (connect to these + GND, NC type)
#define X_LIMIT_PIN   9
#define Y_LIMIT_PIN   10

// ── Machine Parameters (CALIBRATE THESE) ────────────────────
// Steps per mm — depends on motor + driver microstepping + belt/leadscrew
// NEMA17 + A4988 (1/16 step) + GT2 belt + 20T pulley:
//   steps_per_rev = 200 * 16 = 3200
//   mm_per_rev    = 20 teeth * 2mm pitch = 40mm
//   steps_per_mm  = 3200 / 40 = 80
#define STEPS_PER_MM_X  80.0f
#define STEPS_PER_MM_Y  80.0f

// Maximum travel (soft limits in mm)
#define MAX_X_MM  200.0f
#define MAX_Y_MM  150.0f

// Motor speed (steps per second) — reduce if motors skip steps
#define MAX_STEP_RATE_DRAW    2000   // drawing
#define MAX_STEP_RATE_TRAVEL  4000   // rapid travel

// Servo angles
#define SERVO_PEN_UP    90    // degrees — pen is lifted
#define SERVO_PEN_DOWN  30    // degrees — pen touches paper

// Servo settle time after state change (ms)
#define SERVO_SETTLE_MS  150

// ── State ────────────────────────────────────────────────────
Servo penServo;

float pos_x = 0.0f;   // current machine position in mm
float pos_y = 0.0f;

bool pen_down = false;
bool absolute_mode = true;

// ── Serial command buffer ────────────────────────────────────
#define BUFFER_SIZE 128
char cmd_buf[BUFFER_SIZE];
uint8_t buf_idx = 0;

bool hasParam(const String& line, char param);


// ─────────────────────────────────────────────────────────────
//  SETUP
// ─────────────────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);

  // Motor driver pins
  pinMode(X_STEP_PIN, OUTPUT);
  pinMode(X_DIR_PIN,  OUTPUT);
  pinMode(Y_STEP_PIN, OUTPUT);
  pinMode(Y_DIR_PIN,  OUTPUT);
  pinMode(ENABLE_PIN, OUTPUT);
  digitalWrite(ENABLE_PIN, LOW);   // enable drivers (active LOW)

  // Limit switch inputs with internal pull-ups
  pinMode(X_LIMIT_PIN, INPUT_PULLUP);
  pinMode(Y_LIMIT_PIN, INPUT_PULLUP);

  // Servo
  penServo.attach(SERVO_PIN);
  penServo.write(SERVO_PEN_UP);
  delay(300);

  Serial.println("ok");   // signal ready
  Serial.println("; Sketch Machine firmware v1.0 ready");
}


// ─────────────────────────────────────────────────────────────
//  MAIN LOOP  — read serial, parse, execute
// ─────────────────────────────────────────────────────────────
void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (buf_idx > 0) {
        cmd_buf[buf_idx] = '\0';
        processCommand(String(cmd_buf));
        buf_idx = 0;
      }
    } else if (buf_idx < BUFFER_SIZE - 1) {
      cmd_buf[buf_idx++] = c;
    }
  }
}


// ─────────────────────────────────────────────────────────────
//  COMMAND PARSER
// ─────────────────────────────────────────────────────────────
void processCommand(String line) {
  line.trim();
  line.toUpperCase();

  // Strip inline comments
  int semi = line.indexOf(';');
  if (semi >= 0) line = line.substring(0, semi);
  line.trim();
  if (line.length() == 0) { Serial.println("ok"); return; }

  // Ensure drivers are enabled before executing motion commands.
  digitalWrite(ENABLE_PIN, LOW);

  // Soft-reset (GRBL 0x18)
  if (line[0] == 0x18) {
    emergencyStop();
    Serial.println("ok");
    return;
  }

  // ── G-codes ────────────────────────────────────────────────
  if (line.startsWith("G0") || line.startsWith("G00")) {
    float tx = pos_x;
    float ty = pos_y;
    if (hasParam(line, 'X')) {
      float x = parseParam(line, 'X', 0);
      tx = absolute_mode ? x : (pos_x + x);
    }
    if (hasParam(line, 'Y')) {
      float y = parseParam(line, 'Y', 0);
      ty = absolute_mode ? y : (pos_y + y);
    }
    moveTo(tx, ty, MAX_STEP_RATE_TRAVEL);

  } else if (line.startsWith("G1") || line.startsWith("G01")) {
    float tx = pos_x;
    float ty = pos_y;
    if (hasParam(line, 'X')) {
      float x = parseParam(line, 'X', 0);
      tx = absolute_mode ? x : (pos_x + x);
    }
    if (hasParam(line, 'Y')) {
      float y = parseParam(line, 'Y', 0);
      ty = absolute_mode ? y : (pos_y + y);
    }
    float fr = parseParam(line, 'F', (float)MAX_STEP_RATE_DRAW);
    // Convert feed rate mm/min -> steps/sec using average axis calibration.
    float avg_steps_per_mm = (STEPS_PER_MM_X + STEPS_PER_MM_Y) * 0.5f;
    float sps = (fr / 60.0f) * avg_steps_per_mm;
    sps = constrain(sps, 50, MAX_STEP_RATE_DRAW);
    moveTo(tx, ty, (int)sps);

  } else if (line.startsWith("G4") || line.startsWith("G04")) {
    // Dwell: G4 Pxxx  (ms)  or  G4 Sxxx  (seconds)
    float ms = parseParam(line, 'P', 0);
    float s  = parseParam(line, 'S', 0);
    delay((unsigned long)(ms + s * 1000.0f));

  } else if (line.startsWith("G21")) {
    // mm mode — always on, nothing to do

  } else if (line.startsWith("G28")) {
    homeAxes();

  } else if (line.startsWith("G90")) {
    absolute_mode = true;

  } else if (line.startsWith("G91")) {
    absolute_mode = false;

  // ── M-codes ────────────────────────────────────────────────
  } else if (line.startsWith("M03")) {
    float s = parseParam(line, 'S', (float)SERVO_PEN_DOWN);
    penDown((int)s);

  } else if (line.startsWith("M05")) {
    float s = parseParam(line, 'S', (float)SERVO_PEN_UP);
    penUp((int)s);

  } else if (line.startsWith("M2") || line.startsWith("M02")) {
    // End of program
    penUp(SERVO_PEN_UP);
    moveTo(0, 0, MAX_STEP_RATE_TRAVEL);
  }

  Serial.println("ok");
}


// ─────────────────────────────────────────────────────────────
//  MOVEMENT  (Bresenham-based step generator)
// ─────────────────────────────────────────────────────────────
void moveTo(float tx, float ty, int step_rate) {
  // Clamp to soft limits
  tx = constrain(tx, 0, MAX_X_MM);
  ty = constrain(ty, 0, MAX_Y_MM);

  long steps_x = lround((tx - pos_x) * STEPS_PER_MM_X);
  long steps_y = lround((ty - pos_y) * STEPS_PER_MM_Y);

  if (steps_x == 0 && steps_y == 0) return;

  // Direction
  digitalWrite(X_DIR_PIN, steps_x >= 0 ? HIGH : LOW);
  digitalWrite(Y_DIR_PIN, steps_y >= 0 ? HIGH : LOW);

  long ax = abs(steps_x);
  long ay = abs(steps_y);
  long total = max(ax, ay);
  long err = ax - ay;

  // Step period in microseconds
  unsigned long step_us = (unsigned long)(1000000UL / step_rate);
  if (step_us < 6) step_us = 6;

  long rx = ax, ry = ay;

  for (long i = 0; i < total; i++) {
    // Check limit switches every 100 steps
    if (i % 100 == 0) {
      if (digitalRead(X_LIMIT_PIN) == LOW ||
          digitalRead(Y_LIMIT_PIN) == LOW) {
        emergencyStop();
        return;
      }
    }

    long e2 = 2 * err;
    bool doX = false, doY = false;

    if (e2 > -ay) { err -= ay; doX = true; }
    if (e2 <  ax) { err += ax; doY = true; }

    if (doX && rx > 0) {
      digitalWrite(X_STEP_PIN, HIGH);
      rx--;
    }
    if (doY && ry > 0) {
      digitalWrite(Y_STEP_PIN, HIGH);
      ry--;
    }

    delayMicroseconds(2);
    digitalWrite(X_STEP_PIN, LOW);
    digitalWrite(Y_STEP_PIN, LOW);
    delayMicroseconds(step_us - 4);
  }

  pos_x = tx;
  pos_y = ty;
}


// ─────────────────────────────────────────────────────────────
//  HOMING
// ─────────────────────────────────────────────────────────────
void homeAxes() {
  // Simple move-to-origin (no limit switch homing sequence)
  // For real homing: drive in -X, -Y until limit switch triggers
  moveTo(0, 0, MAX_STEP_RATE_TRAVEL);
  pos_x = 0;
  pos_y = 0;
}


// ─────────────────────────────────────────────────────────────
//  PEN CONTROL
// ─────────────────────────────────────────────────────────────
void penDown(int angle) {
  angle = constrain(angle, 0, 180);
  penServo.write(angle);
  delay(SERVO_SETTLE_MS);
  pen_down = true;
}

void penUp(int angle) {
  angle = constrain(angle, 0, 180);
  penServo.write(angle);
  delay(SERVO_SETTLE_MS / 2);
  pen_down = false;
}

void emergencyStop() {
  penServo.write(SERVO_PEN_UP);
  digitalWrite(ENABLE_PIN, HIGH);  // disable drivers
  pos_x = 0; pos_y = 0;
  Serial.println("!STOP");
}


// ─────────────────────────────────────────────────────────────
//  PARAMETER PARSER  (extract letter-value from G-code line)
// ─────────────────────────────────────────────────────────────
float parseParam(const String& line, char param, float defaultVal) {
  int idx = line.indexOf(param);
  if (idx < 0) return defaultVal;
  // Find the number after the letter
  int start = idx + 1;
  int end   = start;
  while (end < (int)line.length() &&
         (isDigit(line[end]) || line[end] == '.' || line[end] == '-')) {
    end++;
  }
  if (end == start) return defaultVal;
  return line.substring(start, end).toFloat();
}

bool hasParam(const String& line, char param) {
  return line.indexOf(param) >= 0;
}
