#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <SPI.h>
#include <Adafruit_ILI9341.h>
#include <XPT2046_Touchscreen.h>

Adafruit_ILI9341 tft(21, 48, 47);  // CS, DC, RESET
XPT2046_Touchscreen ts(38);        // T_CS
WebServer server(80);
const char* NAMES[] = {"SPRINT", "CALIBRATION", "SETTINGS"};
int page = -1;
bool held = false;

void button(int y, const char* label, uint16_t color) {
  tft.fillRoundRect(10, y, 220, 70, 8, color);
  tft.setCursor(20, y + 24);
  tft.print(label);
}

void show() {
  tft.fillScreen(ILI9341_BLACK);
  tft.setCursor(10, 12);
  if (page < 0) {
    tft.print("MENU");
    for (int i = 0; i < 3; i++) button(50 + i * 90, NAMES[i], ILI9341_BLUE);
  } else {
    tft.print(NAMES[page]);
    button(240, "< BACK", ILI9341_RED);
  }
}

void home() {
  server.send(200, "text/html",
    "<meta name=viewport content='width=device-width'>"
    "<form method=post action=/update enctype='multipart/form-data'>"
    "<input type=file name=f> <button>Upload code</button></form>");
}

void upload() {
  HTTPUpload &u = server.upload();
  if (u.status == UPLOAD_FILE_START) Update.begin(UPDATE_SIZE_UNKNOWN);
  else if (u.status == UPLOAD_FILE_WRITE) Update.write(u.buf, u.currentSize);
  else if (u.status == UPLOAD_FILE_END) Update.end(true);
}

void finish() {
  bool ok = !Update.hasError();
  server.send(200, "text/plain", ok ? "Done, restarting" : "Failed");
  delay(500);
  if (ok) ESP.restart();
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("STARTED");
  SPI.begin(37, 36, 35, -1);  // SCK, MISO, MOSI
  tft.begin(8000000);
  tft.setRotation(0);         // 240 wide, 320 tall
  uint8_t mode = 0x00;        // direction and color order for this screen
  tft.sendCommand(ILI9341_MADCTL, &mode, 1);
  tft.setTextSize(3);
  ts.begin();
  ts.setRotation(1);
  show();
  WiFi.softAP("BirdPen", "12345678");
  server.on("/", home);
  server.on("/update", HTTP_POST, finish, upload);
  server.begin();
}

void loop() {
  server.handleClient();
  bool t = ts.touched();
  if (t && !held) {
    TS_Point p = ts.getPoint();
    int y = constrain(map(p.y, 300, 3800, 319, 0), 0, 319);  // flipped
    Serial.printf("TOUCH y=%d\n", y);
    if (page >= 0) {
      if (y >= 230) { page = -1; show(); }
    } else if (y >= 50) {
      int i = min((y - 50) / 90, 2);
      button(50 + i * 90, NAMES[i], ILI9341_ORANGE);
      delay(150);
      page = i;
      show();
    }
  }
  held = t;
  delay(10);
}
