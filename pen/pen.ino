#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <SPI.h>
#include <Adafruit_ILI9341.h>
#include <XPT2046_Touchscreen.h>

const int STEP = 39, DIR = 40, EN = 41;
const bool FLIP = false;           // true if picture is upside down
const bool TOUCH_REVERSE = false;  // true if top/bottom taps are swapped

Adafruit_ILI9341 tft(21, 48, 47);  // CS, DC, RESET
XPT2046_Touchscreen ts(38);
WebServer server(80);
const char* NAMES[] = {"SPRINT", "CALIBRATION", "SETTINGS"};
const uint16_t ACCENT[] = {0x07E0, 0xFD20, 0x07FF};
const uint16_t CARD = 0x2124, HEADER = 0x0015, ACTIVE = 0xFD20;
int page = -1, moving = 0;  // 0 stop, 1 up, 2 down
bool held = false;
unsigned long lastTouch = 0;

void box(int x, int y, int w, int h, uint16_t color, const char* s) {
  tft.fillRoundRect(x, y, w, h, 10, color);
  tft.setCursor(x + (w - (int)strlen(s) * 18) / 2, y + h / 2 - 11);
  tft.print(s);
}

void moveButtons() {
  box(10, 60, 145, 110, moving == 1 ? ACTIVE : CARD, "UP");
  box(165, 60, 145, 110, moving == 2 ? ACTIVE : CARD, "DOWN");
}

void show() {
  tft.fillScreen(ILI9341_BLACK);
  box(0, 0, 320, 48, HEADER, page < 0 ? "MENU" : NAMES[page]);
  if (page < 0) {
    for (int i = 0; i < 3; i++) {
      box(10, 56 + i * 62, 300, 54, CARD, NAMES[i]);
      tft.fillRect(20, 68 + i * 62, 6, 30, ACCENT[i]);
    }
  } else {
    if (page == 1) moveButtons();
    box(10, 182, 300, 50, CARD, "< BACK");
  }
}

void stopMotor() {
  if (!moving) return;
  noTone(STEP);
  moving = 0;
  moveButtons();
}

void startMotor(int d) {
  moving = d;
  moveButtons();
  digitalWrite(EN, LOW);
  digitalWrite(DIR, d == 1);
  delayMicroseconds(5);
  tone(STEP, 300);  // steps per second
}

void press(int x, int y) {
  if (page < 0) {
    if (y < 56) return;
    int i = min((y - 56) / 62, 2);
    box(10, 56 + i * 62, 300, 54, ACTIVE, NAMES[i]);
    delay(120);
    page = i;
    show();
  } else if (y >= 176) {
    stopMotor();
    digitalWrite(EN, HIGH);
    page = -1;
    show();
  } else if (page == 1 && y >= 60) {
    startMotor(x < 160 ? 1 : 2);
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
  if (u.status == UPLOAD_FILE_START) {
    stopMotor();
    digitalWrite(EN, HIGH);
    Update.begin(UPDATE_SIZE_UNKNOWN);
  }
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
  pinMode(EN, OUTPUT);
  digitalWrite(EN, HIGH);  // motor off
  pinMode(DIR, OUTPUT);
  SPI.begin(37, 36, 35, -1);
  tft.begin(8000000);
  tft.setRotation(1);      // 320 wide, 240 tall
  uint8_t mode = FLIP ? 0x80 : 0x40;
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
  if (ts.touched()) {
    if (!held) {
      held = true;
      TS_Point p = ts.getPoint();
      int x = constrain(map(p.y, 300, 3800, 319, 0), 0, 319);
      int y = constrain(map(p.x, 300, 3800, 0, 239), 0, 239);
      if (FLIP) { x = 319 - x; y = 239 - y; }
      if (TOUCH_REVERSE) y = 239 - y;
      Serial.printf("TOUCH x=%d y=%d\n", x, y);
      press(x, y);
    }
    lastTouch = millis();
  } else if (held && millis() - lastTouch > 60) {
    held = false;
    stopMotor();
  }
  delay(2);
}
