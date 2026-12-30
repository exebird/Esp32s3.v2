#include <Wire.h>
#include <Adafruit_SSD1306.h>

Adafruit_SSD1306 oled(128, 64, &Wire, -1);

bool answers(int sda, int scl) {
  Wire.end();
  Wire.begin(sda, scl);
  Wire.beginTransmission(0x3C);
  return Wire.endTransmission() == 0;
}

void setup() {
  Serial.begin(115200);
}

void loop() {
  if (answers(47, 21)) {
    oled.begin(SSD1306_SWITCHCAPVCC, 0x3C, true, false);
    oled.clearDisplay();
    oled.setTextColor(SSD1306_WHITE);
    oled.setTextSize(2);
    oled.setCursor(22, 14);
    oled.print("Testing");
    oled.setCursor(22, 36);
    oled.print("Printer");
    oled.display();
    Serial.println("OK: screen found");
  } else if (answers(21, 47)) {
    Serial.println("SWAPPED: exchange SDA and SCL");
  } else {
    Serial.println("NOT FOUND: check VCC, GND, SDA, SCL");
  }
  delay(1000);
}
