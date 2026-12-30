#include <Wire.h>

const int A = 47, B = 21;  // SDA, SCL

void setup() {
  Serial.begin(115200);
}

void loop() {
  Wire.end();
  pinMode(A, INPUT_PULLDOWN);
  pinMode(B, INPUT_PULLDOWN);
  delay(10);
  Serial.printf("SDA wire: %d  SCL wire: %d\n", digitalRead(A), digitalRead(B));

  pinMode(B, INPUT_PULLUP);
  pinMode(A, OUTPUT);
  digitalWrite(A, LOW);
  delay(10);
  if (!digitalRead(B)) Serial.println("SDA and SCL are TOUCHING");
  pinMode(A, INPUT);

  int found = 0;
  for (int swap = 0; swap < 2; swap++) {
    Wire.begin(swap ? B : A, swap ? A : B);
    for (int addr = 8; addr < 120; addr++) {
      Wire.beginTransmission(addr);
      if (Wire.endTransmission() == 0) {
        Serial.printf("Found 0x%X %s\n", addr, swap ? "(wires swapped)" : "");
        found++;
      }
    }
    Wire.end();
  }
  if (!found) Serial.println("No device found");
  delay(2000);
}
