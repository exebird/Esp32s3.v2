#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <Preferences.h>
#include <SPI.h>
#include <Adafruit_ILI9341.h>
#include <XPT2046_Touchscreen.h>

const int STEP = 39, DIR = 40, EN = 41;
const float STEPS_PER_MM = 25;  // change to match your screw
const bool FLIP = false, TOUCH_REVERSE = false;

#define RGB(h) ((uint16_t)((((h) >> 8) & 0xF800) | (((h) >> 5) & 0x07E0) | (((h) >> 3) & 0x001F)))
const uint16_t BG = RGB(0x424242), NAVY = RGB(0x040C2F), KEY = RGB(0x152861),
  GREY = RGB(0xBDBDBD), ORANGE = RGB(0xFF8200), GREEN = RGB(0x8BC34A),
  RED = RGB(0xF44336), LIGHT = RGB(0xEEE7E7), DARK = RGB(0x757575);
const char* MENU[] = {"print", "calibrate", "settings"};
const char* KEYS[] = {"1","2","3","4","5","6","7","8","9","0",".","x"};
const int ROWS[] = {96, 131, 166, 203};

Adafruit_ILI9341 tft(21, 48, 47);
XPT2046_Touchscreen ts(38);
WebServer server(80);
Preferences prefs;
String entry;
bool fresh = true, held = false;
int page = 1;
long pos = 0;
unsigned long lastTouch = 0;

void text(const String &s, int cx, int cy, int size, uint16_t color) {
  tft.setTextSize(size);
  tft.setTextColor(color);
  tft.setCursor(cx - (int)s.length() * 3 * size, cy - 4 * size);
  tft.print(s);
}

void button(int x, int y, int w, int h, uint16_t bg, const char* s,
            int size = 2, int r = 0, uint16_t fg = GREY) {
  tft.fillRoundRect(x, y, w, h, r, bg);
  text(s, x + w / 2, y + h / 2, size, fg);
}

void showValue() {
  tft.fillRoundRect(75, 15, 167, 70, 3, LIGHT);
  text(entry + " mm", 158, 40, 3, DARK);
  text("at " + String(pos / STEPS_PER_MM, 2) + " mm", 158, 70, 1, DARK);
}

void show() {
  tft.fillScreen(BG);
  for (int i = 0; i < 3; i++)
    button(3, 4 + 78 * i, 59, 76, i == page ? KEY : NAVY, MENU[i], 1);
  tft.fillRect(65, 3, 253, 234, NAVY);
  if (page != 1) return;
  showValue();
  button(252, 15, 62, 32, ORANGE, "home", 2, 0, NAVY);
  for (int i = 0; i < 12; i++)
    button(73 + 60 * (i % 3), ROWS[i / 3], 50, 28, KEY, KEYS[i], 2, 6);
  button(263, 96, 51, 28, GREEN, "up", 2, 0, NAVY);
  button(263, 131, 51, 28, KEY, "1mm");
  button(263, 166, 51, 28, KEY, "10mm");
  button(263, 203, 51, 28, RED, "down", 2, 0, NAVY);
}

void moveSteps(long target) {
  if (target == 0) return;
  digitalWrite(EN, LOW);
  digitalWrite(DIR, target > 0);
  long n = labs(target), done = 0;
  bool released = false;
  while (done < n) {
    int d = max(1200L, 3000 - done * 20);  // gentle start
    digitalWrite(STEP, HIGH);
    delayMicroseconds(d);
    digitalWrite(STEP, LOW);
    delayMicroseconds(d);
    if (++done % 100 == 0) {  // touch again to stop
      bool t = ts.touched();
      if (!t) released = true;
      else if (released) break;
    }
  }
  pos += target > 0 ? done : -done;
  showValue();
}

void typeKey(char k) {
  if (k == 'x') {
    if (entry.length()) entry.remove(entry.length() - 1);
    fresh = false;
  } else {
    if (fresh) { entry = ""; fresh = false; }
    int dot = entry.indexOf('.');
    if (k == '.' && dot >= 0) return;
    if (k == '.' && entry == "") entry = "0";
    if (dot >= 0 && entry.length() - dot > 2) return;
    if (entry.length() >= 6) return;
    entry += k;
    if (entry.toFloat() > 200) entry = "200";
  }
  prefs.putString("d", entry);
  showValue();
}

bool in(int x, int y, int bx, int by, int w, int h) {
  return x >= bx - 3 && x < bx + w + 3 && y >= by - 3 && y < by + h + 3;
}

void preset(const char* v) {
  entry = v;
  fresh = true;
  prefs.putString("d", entry);
  showValue();
}

void press(int x, int y) {
  for (int i = 0; i < 3; i++)
    if (in(x, y, 3, 4 + 78 * i, 59, 76)) {
      page = i;
      if (page != 1) digitalWrite(EN, HIGH);
      show();
      return;
    }
  if (page != 1) return;
  for (int i = 0; i < 12; i++)
    if (in(x, y, 73 + 60 * (i % 3), ROWS[i / 3], 50, 28)) { typeKey(KEYS[i][0]); return; }
  long dist = lround(entry.toFloat() * STEPS_PER_MM);
  if (in(x, y, 252, 15, 62, 32)) moveSteps(-pos);
  else if (in(x, y, 263, 96, 51, 28)) moveSteps(dist);
  else if (in(x, y, 263, 203, 51, 28)) moveSteps(-dist);
  else if (in(x, y, 263, 131, 51, 28)) preset("1");
  else if (in(x, y, 263, 166, 51, 28)) preset("10");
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
  pinMode(STEP, OUTPUT);
  pinMode(DIR, OUTPUT);
  pinMode(EN, OUTPUT);
  digitalWrite(EN, HIGH);
  prefs.begin("cal");
  entry = prefs.getString("d", "1");
  SPI.begin(37, 36, 35, -1);
  tft.begin(8000000);
  tft.setRotation(1);
  uint8_t mode = FLIP ? 0x80 : 0x40;
  tft.sendCommand(ILI9341_MADCTL, &mode, 1);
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
  }
  delay(2);
}
