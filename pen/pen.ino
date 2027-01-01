const int STEP = 39, DIR = 40, EN = 41;
int n = 0;

void setup() {
  Serial.begin(115200);
  pinMode(STEP, OUTPUT);
  pinMode(DIR, OUTPUT);
  pinMode(EN, OUTPUT);
  digitalWrite(DIR, HIGH);
  digitalWrite(EN, LOW);   // driver on
}

void loop() {
  if (!Serial.available()) return;
  delay(20);
  while (Serial.available()) Serial.read();
  digitalWrite(STEP, HIGH);
  delay(5);
  digitalWrite(STEP, LOW);
  Serial.print("Step ");
  Serial.println(++n);
}
