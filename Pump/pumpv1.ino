int motorPin = 9;
int potPin = A0;

float ms_per_unit = 800.0;

void setup() {
  pinMode(motorPin, OUTPUT);
  Serial.begin(9600);
}

void loop() {
  int glucose = analogRead(potPin);

  float dose_units = map(glucose, 0, 1023, 0, 5); // 0–5 units

  int dose_time = dose_units * ms_per_unit;

  Serial.print("Glucose: ");
  Serial.print(glucose);
  Serial.print(" | Dose Units: ");
  Serial.print(dose_units);
  Serial.print(" | Time: ");
  Serial.println(dose_time);

  if (dose_units > 0.5) {
    digitalWrite(motorPin, HIGH);
    delay(dose_time);
    digitalWrite(motorPin, LOW);
  }

  delay(2000);
}