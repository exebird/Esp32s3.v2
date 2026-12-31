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
const uint16_t ACCENT[] = {0x07E0, 0xFD20, 0x07FF};  // green, orange, cyan
const uint16_t CARD = 0x2124, HEADER = 0x0015;
int page = -1;
bool held = false;

void centered(const char* s, int y) {
  tft.setCursor((240 - (int)strlen(s) * 18) / 2, y);
  tft.print(s);
}

void header(const char* title) {
  tft.fillScreen(ILI9341_BLACK);
  tft.fillRect(0, 0, 240, 56, HEADER);
  centered(title, 17);
}

void card(int i, uint16_t color) {
  int y = 68 + i * 84;
  tft.fillRoundRect(12, y, 216, 72, 10, color);
  tft.fillRect(24, y + 58, 192, 4, ACCENT[i]);
  centered(NAMES[i], y + 22);
}

void show() {
  if (page < 0) {
    header("MENU");
    for (int i = 0; i < 3; i++) card(i, CARD);
  } else {
    header(NAMES[page]);
    tft.fillRect(60, 130, 120, 6, ACCENT[page]);
    tft.fillRoundRect(12, 236, 216, 72, 10, CARD);
    centered("< BACK", 260);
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
  SPI.begin(37, 36, 35, -1);  // SCK, MISO, MOSI
  tft.begin(8000000);
  tft.setRotation(0);         // 240 wide, 320 tall
  uint8_t mode = 0x20;        // upright, not mirrored, correct colors
  tft.sendCommand(ILI9341_MADCTL, &mode, 1);
  tft.setTextSize(3);
  tft.setTextWrap(false);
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
    int y = constrain(map(p.y, 300, 3800, 319, 0), 0, 319);
    Serial.printf("TOUCH y=%d\n", y);
    if (page >= 0) {
      if (y >= 230) { page = -1; show(); }
    } else if (y >= 64) {
      int i = min((y - 68) / 84, 2);
      card(i, HEADER);
      delay(150);
      page = i;
      show();
    }
  }
  held = t;
  delay(10);
}
