#include <Wire.h>
#include <Adafruit_SSD1306.h>

Adafruit_SSD1306 oled(128, 64, &Wire, -1);

void setup() {
  Wire.begin(47, 21);  // SDA, SCL
  oled.begin(SSD1306_SWITCHCAPVCC, 0x3C, true, false);
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(2);
  oled.setCursor(22, 14);
  oled.print("Testing");
  oled.setCursor(22, 36);
  oled.print("Printer");
  oled.display();
}

void loop() {}
