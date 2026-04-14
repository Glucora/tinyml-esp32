// ============================================================
// Glucora Smart Insulin Pump - Arduino Simulation
// Tinkercad version: Potentiometer = glucose input
// DC Motor = pump, TIP120 transistor driver
// ============================================================

// ── Pin Definitions ─────────────────────────────────────────
const int GLUCOSE_PIN   = A0;   // Potentiometer → simulated glucose
const int PUMP_PIN      = 9;    // PWM → TIP120 base → pump motor
const int LED_PIN       = 13;   // Built-in LED = pump active indicator
const int ALERT_PIN     = 8;    // Buzzer or LED = safety alert

// ── Calibration ─────────────────────────────────────────────
const float MS_PER_UNIT        = 3000.0;  // ms of pump ON per 1 unit insulin
const float MIN_DOSE_UNITS     = 0.5;     // ignore doses below this
const float MAX_DOSE_UNITS     = 10.0;    // hard cap — SAFETY LIMIT
const float MAX_SINGLE_BOLUS   = 5.0;     // max bolus per delivery
const unsigned long MIN_DOSE_INTERVAL_MS = 300000UL; // 5 min between doses

// ── Glucose Thresholds (mg/dL) ───────────────────────────────
const int GLUCOSE_VERY_LOW  = 54;
const int GLUCOSE_LOW       = 70;
const int GLUCOSE_TARGET    = 100;
const int GLUCOSE_HIGH      = 180;
const int GLUCOSE_VERY_HIGH = 250;

// ── IOB Tracking ────────────────────────────────────────────
float iob_total        = 0.0;   // current insulin on board
const float DIA_HOURS  = 4.0;   // duration of insulin action (hours)
const float DECAY_RATE = 1.0 / (DIA_HOURS * 60.0); // per minute linear

// ── State ───────────────────────────────────────────────────
unsigned long lastDoseTime    = 0;
unsigned long lastDecayUpdate = 0;
unsigned long lastReadingTime = 0;
bool pumpRunning              = false;
float lastGlucose             = 0;
int   readingCount            = 0;

// ============================================================
void setup() {
  Serial.begin(9600);
  pinMode(PUMP_PIN,  OUTPUT);
  pinMode(LED_PIN,   OUTPUT);
  pinMode(ALERT_PIN, OUTPUT);
  digitalWrite(PUMP_PIN,  LOW);
  digitalWrite(LED_PIN,   LOW);
  digitalWrite(ALERT_PIN, LOW);

  Serial.println("===========================================");
  Serial.println("  GLUCORA SMART PUMP - SIMULATION START   ");
  Serial.println("===========================================");
  Serial.println("FORMAT: glucose_mg_dl,dose_units,iob_units,status");
  Serial.println("-------------------------------------------");
}

// ============================================================
void loop() {
  unsigned long now = millis();

  // ── 1. Read glucose every 5 seconds ──────────────────────
  if (now - lastReadingTime >= 5000) {
    lastReadingTime = now;

    float glucose = readGlucose();
    lastGlucose   = glucose;
    readingCount++;

    // ── 2. Decay IOB ──────────────────────────────────────
    float minutesElapsed = (now - lastDecayUpdate) / 60000.0;
    if (lastDecayUpdate == 0) minutesElapsed = 0;
    decayIOB(minutesElapsed);
    lastDecayUpdate = now;

    // ── 3. Compute dose ───────────────────────────────────
    float dose = computeDose(glucose, iob_total);

    // ── 4. Safety checks ──────────────────────────────────
    String status = "OK";
    bool   shouldDose = true;

    if (glucose < GLUCOSE_LOW) {
      status    = "HYPOGLYCEMIA_BLOCKED";
      shouldDose = false;
      triggerAlert(3);
    } else if (glucose < GLUCOSE_TARGET) {
      status    = "BELOW_TARGET_BLOCKED";
      shouldDose = false;
    } else if (iob_total >= MAX_DOSE_UNITS) {
      status    = "HIGH_IOB_BLOCKED";
      shouldDose = false;
      triggerAlert(2);
    } else if (dose < MIN_DOSE_UNITS) {
      status    = "DOSE_TOO_SMALL";
      shouldDose = false;
    } else if ((now - lastDoseTime) < MIN_DOSE_INTERVAL_MS && lastDoseTime != 0) {
      status    = "TOO_SOON";
      shouldDose = false;
    } else if (dose > MAX_SINGLE_BOLUS) {
      dose   = MAX_SINGLE_BOLUS;
      status = "DOSE_CAPPED";
    }

    // ── 5. Deliver dose ───────────────────────────────────
    if (shouldDose && dose > 0) {
      deliverDose(dose);
      iob_total  += dose;
      lastDoseTime = now;
      status       = "DELIVERED";
    }

    // ── 6. Log to Serial (backend reads this) ─────────────
    logReading(glucose, shouldDose ? dose : 0.0, iob_total, status);
  }
}

// ============================================================
// Read potentiometer → map to glucose range 40–400 mg/dL
// ============================================================
float readGlucose() {
  int   raw     = analogRead(GLUCOSE_PIN);          // 0–1023
  float glucose = map(raw, 0, 1023, 40, 400);       // mg/dL range
  return glucose;
}

// ============================================================
// Simple proportional dose algorithm
// Real system: replace with AI model output via Serial/BT
// ============================================================
float computeDose(float glucose, float currentIOB) {
  if (glucose <= GLUCOSE_TARGET) return 0.0;

  // Correction factor: 1 unit drops glucose by ~50 mg/dL (ISF)
  const float ISF = 50.0;
  float correctionDose = (glucose - GLUCOSE_TARGET) / ISF;

  // Subtract active IOB to avoid stacking
  float netDose = correctionDose - currentIOB;

  if (netDose < 0) netDose = 0;

  // Cap
  if (netDose > MAX_SINGLE_BOLUS) netDose = MAX_SINGLE_BOLUS;

  return netDose;
}

// ============================================================
// Activate pump for calculated duration
// ============================================================
void deliverDose(float units) {
  unsigned long durationMs = (unsigned long)(units * MS_PER_UNIT);

  Serial.print(">>> PUMP ON: ");
  Serial.print(units, 2);
  Serial.print(" units | Duration: ");
  Serial.print(durationMs);
  Serial.println(" ms");

  digitalWrite(LED_PIN,  HIGH);
  analogWrite(PUMP_PIN,  200);   // PWM ~78% — adjust for your motor

  delay(durationMs);             // pump runs for calculated time

  analogWrite(PUMP_PIN,  0);
  digitalWrite(LED_PIN,  LOW);

  Serial.println(">>> PUMP OFF");
}

// ============================================================
// Linear IOB decay
// ============================================================
void decayIOB(float minutes) {
  if (iob_total <= 0) return;
  float decayed = iob_total * DECAY_RATE * minutes;
  iob_total -= decayed;
  if (iob_total < 0) iob_total = 0;
}

// ============================================================
// Alert: flash ALERT_PIN N times
// ============================================================
void triggerAlert(int times) {
  for (int i = 0; i < times; i++) {
    digitalWrite(ALERT_PIN, HIGH);
    delay(200);
    digitalWrite(ALERT_PIN, LOW);
    delay(200);
  }
}

// ============================================================
// Log reading to Serial in CSV format
// Backend (ESP32/Python bridge) reads this and POSTs to Supabase
// ============================================================
void logReading(float glucose, float dose, float iob, String status) {
  // CSV line: index,glucose,dose,iob,status
  Serial.print(readingCount);
  Serial.print(",");
  Serial.print(glucose, 1);
  Serial.print(",");
  Serial.print(dose, 2);
  Serial.print(",");
  Serial.print(iob, 3);
  Serial.print(",");
  Serial.println(status);
}