#include <Servo.h>

// ── Pin configuration ─────────────────────────────────────────────
#define IR_SENSOR   7
#define BUTTON      2
#define BUZZER      3
#define CAR_RED     4
#define CAR_GREEN   5
#define CAR_YELLOW  6
#define PED_RED     10
#define PED_GREEN   11
#define SERVO_PIN   9

// ── SG90 angles ───────────────────────────────────────────────────
// 90° = gate UP   = traffic flows freely      (idle state)
//  0° = gate DOWN = barrier blocks traffic    (pedestrian crossing)
#define GATE_UP    90
#define GATE_DOWN   0
// ── Timing ────────────────────────────────────────────────────────
#define DEBOUNCE_MS      50
#define CAR_TIMEOUT_MS 3000
#define YELLOW_MS      2000
#define RED_PAUSE_MS    500
#define WALK_SECONDS      7
#define BUZZER_BEEP_ON   300
#define BUZZER_BEEP_OFF  300
#define RESET_PAUSE_MS  1000

// ── State machine ─────────────────────────────────────────────────
enum State {
  ST_IDLE,
  ST_CAR_WAIT,
  ST_YELLOW,
  ST_STOP,
  ST_WALK,
  ST_RESET
};

// ── Globals ───────────────────────────────────────────────────────
Servo         gateServo;
State         state               = ST_IDLE;
unsigned long stateEnter          = 0;
bool          pedestrianRequested = false;
unsigned long buzzerLastToggle    = 0;
bool          buzzerState         = false;
int           walkSecondsLeft     = WALK_SECONDS;
unsigned long walkLastTick        = 0;

// ── Car detected: IR sensor LOW = car present ─────────────────────
bool carDetected() {
  return digitalRead(IR_SENSOR) == LOW;
}

// ── Button: INPUT_PULLUP so pressed = LOW ─────────────────────────
bool buttonPressed() {
  if (digitalRead(BUTTON) == HIGH) return false;
  delay(DEBOUNCE_MS);
  if (digitalRead(BUTTON) == HIGH) return false;
  while (digitalRead(BUTTON) == LOW);  // wait for finger to lift
  delay(DEBOUNCE_MS);
  return true;
}

// ── Set all 5 lights in one call ──────────────────────────────────
void setLights(int cR, int cY, int cG, int pR, int pG) {
  digitalWrite(CAR_RED,    cR);
  digitalWrite(CAR_YELLOW, cY);
  digitalWrite(CAR_GREEN,  cG);
  digitalWrite(PED_RED,    pR);
  digitalWrite(PED_GREEN,  pG);
}

// ── Move SG90 and wait for it to physically arrive ────────────────
void moveServo(int angle) {
  gateServo.write(angle);
  delay(700);
}

// ── Stop buzzer ───────────────────────────────────────────────────
void buzzerOff() {
  digitalWrite(BUZZER, LOW);
  buzzerState = false;
}

// ── State transitions ─────────────────────────────────────────────
void enterState(State next) {
  state      = next;
  stateEnter = millis();

  switch (next) {

    // Idle: car green, ped red, gate UP (traffic flows)
    case ST_IDLE:
      buzzerOff();
      pedestrianRequested = false;
      setLights(LOW, LOW, HIGH, HIGH, LOW);
      moveServo(GATE_UP);
      Serial.println("[IDLE] Car:GREEN | Ped:RED | Gate:UP");
      Serial.println("[IDLE] Waiting for pedestrian button...");
      break;

    // Car detected after button press — hold on green, wait for car
    case ST_CAR_WAIT:
      setLights(LOW, LOW, HIGH, HIGH, LOW);
      Serial.println("[CAR WAIT] Car on road — holding until clear...");
      break;

    // Warn traffic: yellow
    case ST_YELLOW:
      setLights(LOW, HIGH, LOW, HIGH, LOW);
      Serial.println("[YELLOW] Car:YELLOW | Ped:RED");
      break;

    // Stop traffic: car red
    case ST_STOP:
      setLights(HIGH, LOW, LOW, HIGH, LOW);
      Serial.println("[STOP] Car:RED | Ped:RED");
      break;

    // Pedestrian crosses: ped green, gate DOWN blocks traffic, buzzer beeps
    case ST_WALK:
      setLights(HIGH, LOW, LOW, LOW, HIGH);
      moveServo(GATE_DOWN);
      walkSecondsLeft  = WALK_SECONDS;
      walkLastTick     = millis();
      buzzerLastToggle = millis();
      buzzerState      = false;
      Serial.println("[WALK] Car:RED | Ped:GREEN | Gate:DOWN");
      Serial.print("[WALK] Crossing for ");
      Serial.print(WALK_SECONDS);
      Serial.println("s — buzzer active.");
      break;

    // Reset: restore traffic, gate UP
    case ST_RESET:
      buzzerOff();
      setLights(LOW, LOW, HIGH, HIGH, LOW);
      moveServo(GATE_UP);
      Serial.println("[RESET] Crossing done | Car:GREEN | Gate:UP");
      break;
  }
}

// ── Setup ─────────────────────────────────────────────────────────
void setup() {
  Serial.begin(9600);

  // Inputs
  pinMode(IR_SENSOR, INPUT);
  pinMode(BUTTON,    INPUT_PULLUP);

  // Outputs
  pinMode(BUZZER,     OUTPUT);
  pinMode(CAR_RED,    OUTPUT);
  pinMode(CAR_GREEN,  OUTPUT);
  pinMode(CAR_YELLOW, OUTPUT);
  pinMode(PED_RED,    OUTPUT);
  pinMode(PED_GREEN,  OUTPUT);

  // All outputs LOW before servo attaches
  digitalWrite(BUZZER,     LOW);
  digitalWrite(CAR_RED,    LOW);
  digitalWrite(CAR_GREEN,  LOW);
  digitalWrite(CAR_YELLOW, LOW);
  digitalWrite(PED_RED,    LOW);
  digitalWrite(PED_GREEN,  LOW);

  // Attach SG90 — standard pulse range works for all SG90 variants
  gateServo.attach(SERVO_PIN);
  delay(200);

  // Boot position: gate UP (90°) — traffic allowed at startup
  gateServo.write(GATE_UP);
  delay(800);

  // Re-assert all LOW after servo boot pulse settles
  digitalWrite(CAR_RED,    LOW);
  digitalWrite(CAR_GREEN,  LOW);
  digitalWrite(CAR_YELLOW, LOW);
  digitalWrite(PED_RED,    LOW);
  digitalWrite(PED_GREEN,  LOW);
  digitalWrite(BUZZER,     LOW);

  Serial.println("==================================");
  Serial.println("  Pedestrian Crossing System");
  Serial.println("==================================");
  Serial.println("  IR Sensor : pin 7  (LOW=car)");
  Serial.println("  Button    : pin 2  (LOW=pressed)");
  Serial.println("  Buzzer    : pin 3");
  Serial.println("  Car lights: R=4 G=5 Y=6");
  Serial.println("  Ped lights: R=10 G=11");
  Serial.println("  SG90 Servo: pin 9");
  Serial.println("  90deg=UP(allow) | 0deg=DOWN(block)");
  Serial.println("==================================");
  Serial.println("  Logic:");
  Serial.println("  Button pressed + NO car  -> walk now");
  Serial.println("  Button pressed + car seen -> wait, then walk");
  Serial.println("==================================");

  enterState(ST_IDLE);
}

// ── Main loop ─────────────────────────────────────────────────────
void loop() {
  unsigned long now = millis();

  switch (state) {

    // ── Wait for pedestrian button ────────────────────────────────
    case ST_IDLE:
      if (buttonPressed()) {
        pedestrianRequested = true;
        Serial.println(">> Button pressed — crossing requested!");
        if (carDetected()) {
          Serial.println(">> Car detected — waiting for road to clear.");
          enterState(ST_CAR_WAIT);
        } else {
          Serial.println(">> No car — starting crossing sequence.");
          enterState(ST_YELLOW);
        }
      }
      break;

    // ── Car on road: wait until gone or timeout ───────────────────
    case ST_CAR_WAIT:
      if (!carDetected()) {
        Serial.println(">> Car cleared — proceeding.");
        enterState(ST_YELLOW);
      } else if (now - stateEnter >= CAR_TIMEOUT_MS) {
        Serial.println(">> Car timeout — proceeding anyway.");
        enterState(ST_YELLOW);
      }
      break;

    // ── Yellow warning: 2 seconds ─────────────────────────────────
    case ST_YELLOW:
      if (now - stateEnter >= YELLOW_MS) {
        enterState(ST_STOP);
      }
      break;

    // ── Red pause before walk: 0.5 seconds ───────────────────────
    case ST_STOP:
      if (now - stateEnter >= RED_PAUSE_MS) {
        enterState(ST_WALK);
      }
      break;

    // ── Walk: ped green + gate down + buzzer beeping ──────────────
    case ST_WALK: {

      // Non-blocking buzzer toggle
      unsigned long buzzerElapsed = now - buzzerLastToggle;
      if (!buzzerState && buzzerElapsed >= BUZZER_BEEP_OFF) {
        digitalWrite(BUZZER, HIGH);
        buzzerState      = true;
        buzzerLastToggle = now;
      } else if (buzzerState && buzzerElapsed >= BUZZER_BEEP_ON) {
        digitalWrite(BUZZER, LOW);
        buzzerState      = false;
        buzzerLastToggle = now;
      }

      // Countdown every second
      if (now - walkLastTick >= 1000) {
        walkLastTick = now;
        walkSecondsLeft--;
        Serial.print(">> Walk time left: ");
        Serial.print(walkSecondsLeft);
        Serial.println("s");
      }

      // Time up — go to reset
      if (walkSecondsLeft <= 0) {
        enterState(ST_RESET);
      }
      break;
    }

    // ── Reset: short pause then back to idle ──────────────────────
    case ST_RESET:
      if (now - stateEnter >= RESET_PAUSE_MS) {
        enterState(ST_IDLE);
      }
      break;
  }
}