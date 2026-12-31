#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <Preferences.h>
#include <SPI.h>
#include <Adafruit_ILI9341.h>
#include <XPT2046_Touchscreen.h>

const int STEP = 39, DIR = 40, EN = 41;
const bool FLIP = false, TOUCH_REVERSE = false;

#define RGB(h) ((uint16_t)((((h) >> 8) & 0xF800) | (((h) >> 5) & 0x07E0) | (((h) >> 3) & 0x001F)))
const uint16_t BG = RGB(0x424242), NAVY = RGB(0x040C2F), KEY = RGB(0x152861),
  GREY = RGB(0xBDBDBD), ORANGE = RGB(0xFF8200), GREEN = RGB(0x8BC34A),
  RED = RGB(0xF44336), LIGHT = RGB(0xEEE7E7), DARK = RGB(0x757575);
const char* MENU[] = {"print", "calibrate", "settings"};
const char* GROUPS[] = {"Exposure", "Movement", "Peeling", "Layers"};
const char* KEYS[] = {"1","2","3","4","5","6","7","8","9","0",".","x"};
const int ROWS[] = {96, 131, 166, 203};

struct Setting { const char* name; const char* unit; const char* def; byte group; };
const Setting ITEMS[] = {
  {"Normal exposure", "s", "2.5", 1}, {"Bottom exposure", "s", "30", 1},
  {"Bottom layers", "", "5", 1 | 8}, {"Light-off delay", "s", "0.5", 1},
  {"Wait before exposure", "s", "0.5", 1}, {"Wait after exposure", "s", "0", 1},
  {"Wait after lift", "s", "0", 1},
  {"Bottom lift speed", "mm/min", "60", 2}, {"Normal lift speed", "mm/min", "90", 2},
  {"Bottom retract speed", "mm/min", "150", 2}, {"Normal retract speed", "mm/min", "150", 2},
  {"Bottom lift distance", "mm", "6", 2}, {"Normal lift distance", "mm", "6", 2},
  {"2nd lift distance", "mm", "4", 2}, {"2nd lift speed", "mm/min", "150", 2},
  {"2nd retract speed", "mm/min", "60", 2}, {"Acceleration", "mm/s2", "50", 2},
  {"Motor steps per mm", "", "25", 2}, {"Homing speed", "mm/min", "150", 2},
  {"Peeling speed", "mm/min", "60", 4}, {"Peeling distance", "mm", "3", 4},
  {"Separation speed", "mm/min", "120", 4}, {"Separation distance", "mm", "3", 4},
  {"Pause before peel", "s", "0.5", 4}, {"Pause after peel", "s", "0.5", 4},
  {"Retract speed", "mm/min", "150", 4}, {"Lift acceleration", "mm/s2", "50", 4},
  {"Retract acceleration", "mm/s2", "50", 4},
  {"Layer height", "mm", "0.05", 8}
};
const int COUNT = sizeof(ITEMS) / sizeof(ITEMS[0]), STEPS_ITEM = 17;

Adafruit_ILI9341 tft(21, 48, 47);
XPT2046_Touchscreen ts(38);
WebServer server(80);
Preferences prefs;
String entry, edit;
bool fresh = true, held = false;
int page = 1, view = 0, group = 0, sheet = 0, item = 0, list[COUNT], found = 0;
long pos = 0;
unsigned long lastTouch = 0;

String value(int i) {
  return prefs.getString(("s" + String(i)).c_str(), ITEMS[i].def);
}

float stepsPerMm() {
  float s = value(STEPS_ITEM).toFloat();
  return s > 0 ? s : 25;
}

void text(const String &s, int cx, int cy, int size, uint16_t color) {
  tft.setTextSize(size);
  tft.setTextColor(color);
  tft.setCursor(cx - (int)s.length() * 3 * size, cy - 4 * size);
  tft.print(s);
}

void button(int x, int y, int w, int h, uint16_t bg, const String &s,
            int size = 2, int r = 0, uint16_t fg = GREY) {
  tft.fillRoundRect(x, y, w, h, r, bg);
  text(s, x + w / 2, y + h / 2, size, fg);
}

void keypad() {
  for (int i = 0; i < 12; i++)
    button(73 + 60 * (i % 3), ROWS[i / 3], 50, 28, KEY, KEYS[i], 2, 6);
}

void showValue() {
  tft.fillRoundRect(75, 15, 167, 70, 3, LIGHT);
  if (page == 1) {
    text(entry + " mm", 158, 40, 3, DARK);
    text("at " + String(pos / stepsPerMm(), 2) + " mm", 158, 70, 1, DARK);
  } else {
    text(ITEMS[item].name, 158, 26, 1, DARK);
    text(edit, 158, 50, 3, DARK);
    text(ITEMS[item].unit, 158, 74, 1, DARK);
  }
}

void showSettings() {
  if (view == 0) {
    for (int i = 0; i < 4; i++)
      button(75, 15 + 55 * i, 233, 48, KEY, GROUPS[i], 2, 6);
  } else if (view == 1) {
    text(GROUPS[group], 158, 21, 2, ORANGE);
    button(258, 8, 54, 26, ORANGE, "back", 1, 0, NAVY);
    found = 0;
    for (int i = 0; i < COUNT; i++)
      if (ITEMS[i].group & (1 << group)) list[found++] = i;
    for (int r = 0; r < 4 && sheet * 4 + r < found; r++) {
      int i = list[sheet * 4 + r], y = 42 + 40 * r;
      String v = value(i) + " " + ITEMS[i].unit;
      tft.fillRoundRect(71, y, 241, 35, 6, KEY);
      tft.setTextSize(1);
      tft.setTextColor(GREY);
      tft.setCursor(77, y + 6);
      tft.print(ITEMS[i].name);
      tft.setTextColor(GREEN);
      tft.setCursor(306 - 6 * (int)v.length(), y + 21);
      tft.print(v);
    }
    int sheets = (found + 3) / 4;
    if (sheets > 1) {
      button(71, 206, 60, 28, KEY, "<", 2, 6);
      text(String(sheet + 1) + "/" + String(sheets), 191, 220, 2, GREY);
      button(252, 206, 60, 28, KEY, ">", 2, 6);
    }
  } else {
    showValue();
    button(252, 15, 62, 32, ORANGE, "back", 2, 0, NAVY);
    keypad();
    button(263, 96, 51, 28, GREEN, "save", 2, 0, NAVY);
    button(263, 131, 51, 28, RED, "clear", 1, 0, NAVY);
  }
}

void show() {
  tft.fillScreen(BG);
  for (int i = 0; i < 3; i++)
    button(3, 4 + 78 * i, 59, 76, i == page ? KEY : NAVY, MENU[i], 1);
  tft.fillRect(65, 3, 253, 234, NAVY);
  if (page == 2) showSettings();
  if (page != 1) return;
  showValue();
  button(252, 15, 62, 32, ORANGE, "home", 2, 0, NAVY);
  keypad();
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
    long d = max(1200L, 3000L - done * 20);
    digitalWrite(STEP, HIGH);
    delayMicroseconds(d);
    digitalWrite(STEP, LOW);
    delayMicroseconds(d);
    if (++done % 100 == 0) {
      bool t = ts.touched();
      if (!t) released = true;
      else if (released) break;
    }
  }
  pos += target > 0 ? done : -done;
  showValue();
}

void typeKey(String &s, char k) {
  if (k == 'x') {
    if (s.length()) s.remove(s.length() - 1);
    fresh = false;
    return;
  }
  if (fresh) { s = ""; fresh = false; }
  int dot = s.indexOf('.');
  if (k == '.' && dot >= 0) return;
  if (k == '.' && s == "") s = "0";
  if (dot >= 0 && s.length() - dot > 2) return;
  if (s.length() >= 6) return;
  s += k;
}

bool in(int x, int y, int bx, int by, int w, int h) {
  return x >= bx - 2 && x < bx + w + 2 && y >= by - 2 && y < by + h + 2;
}

int keyAt(int x, int y) {
  for (int i = 0; i < 12; i++)
    if (in(x, y, 73 + 60 * (i % 3), ROWS[i / 3], 50, 28)) return i;
  return -1;
}

void preset(const char* v) {
  entry = v;
  fresh = true;
  prefs.putString("d", entry);
  showValue();
}

void pressSettings(int x, int y) {
  if (view == 0) {
    for (int i = 0; i < 4; i++)
      if (in(x, y, 75, 15 + 55 * i, 233, 48)) {
        group = i; sheet = 0; view = 1; show(); return;
      }
  } else if (view == 1) {
    int sheets = (found + 3) / 4;
    if (in(x, y, 258, 8, 54, 30)) { view = 0; show(); }
    else if (sheets > 1 && in(x, y, 71, 206, 60, 28)) { sheet = (sheet + sheets - 1) % sheets; show(); }
    else if (sheets > 1 && in(x, y, 252, 206, 60, 28)) { sheet = (sheet + 1) % sheets; show(); }
    else
      for (int r = 0; r < 4 && sheet * 4 + r < found; r++)
        if (in(x, y, 71, 42 + 40 * r, 241, 35)) {
          item = list[sheet * 4 + r];
          edit = value(item);
          fresh = true; view = 2; show(); return;
        }
  } else {
    int k = keyAt(x, y);
    if (k >= 0) { typeKey(edit, KEYS[k][0]); showValue(); }
    else if (in(x, y, 252, 15, 62, 32)) { view = 1; show(); }
    else if (in(x, y, 263, 131, 51, 28)) { edit = ""; fresh = false; showValue(); }
    else if (in(x, y, 263, 96, 51, 28)) {
      if (edit.length()) prefs.putString(("s" + String(item)).c_str(), edit);
      view = 1; show();
    }
  }
}

void press(int x, int y) {
  for (int i = 0; i < 3; i++)
    if (in(x, y, 3, 4 + 78 * i, 59, 76)) {
      page = i; view = 0; fresh = true;
      if (page != 1) digitalWrite(EN, HIGH);
      show();
      return;
    }
  if (page == 2) { pressSettings(x, y); return; }
  if (page != 1) return;
  int k = keyAt(x, y);
  if (k >= 0) {
    typeKey(entry, KEYS[k][0]);
    if (entry.toFloat() > 200) entry = "200";
    prefs.putString("d", entry);
    showValue();
    return;
  }
  long dist = lround(entry.toFloat() * stepsPerMm());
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
      press(x, y);
    }
    lastTouch = millis();
  } else if (held && millis() - lastTouch > 60) {
    held = false;
  }
  delay(2);
}
// end
