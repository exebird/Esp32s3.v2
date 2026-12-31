#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <Preferences.h>
#include <SPI.h>
#include <Adafruit_ILI9341.h>
#include <XPT2046_Touchscreen.h>

const int STEP = 39, DIR = 40, EN = 41;
const bool FLIP = false, TOUCH_REVERSE = false;
const uint32_t SPI_SPEED = 20000000;  // use 8000000 if screen glitches

#define RGB(h) ((uint16_t)((((h) >> 8) & 0xF800) | (((h) >> 5) & 0x07E0) | (((h) >> 3) & 0x001F)))
const uint16_t BG = RGB(0x424242), NAVY = RGB(0x040C2F), KEY = RGB(0x152861),
  GREY = RGB(0xBDBDBD), ORANGE = RGB(0xFF8200), GREEN = RGB(0x8BC34A),
  RED = RGB(0xF44336), LIGHT = RGB(0xEEE7E7), DARK = RGB(0x757575);
const char* MENU[] = {"print", "calibrate", "settings"};
const char* GROUPS[] = {"Exposure", "Movement", "Peeling", "Layers"};
const char* KEYS[] = {"1","2","3","4","5","6","7","8","9","0",".","x"};
const int ROWS[] = {96, 131, 166, 203};
const int OX = 65, OY = 3, PW = 253, PH = 234;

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
GFXcanvas16 cv(PW, PH), live(160, 18);
WebServer server(80);
Preferences prefs;
String entry, edit;
bool fresh = true, armed = false, down = false, dragged = false, used = false;
int page = 1, view = 0, group = 0, item = 0, list[COUNT], found = 0;
int scroll = 0, startScroll = 0, sx = 0, sy = 0;
long pos = 0;
float spm = 25;
unsigned long lastTouch = 0;

String keyOf(int i) { return "s" + String(i); }

String value(int i) {
  if (prefs.isKey(keyOf(i).c_str())) return prefs.getString(keyOf(i).c_str());
  return ITEMS[i].def;
}

bool changed(int i) { return value(i).toFloat() != String(ITEMS[i].def).toFloat(); }

void loadSteps() {
  spm = value(STEPS_ITEM).toFloat();
  if (spm <= 0) spm = 25;
}

void resetItem(int i) {
  if (prefs.isKey(keyOf(i).c_str())) prefs.remove(keyOf(i).c_str());
}

void write(const String &s, int x, int y, int size, uint16_t color) {
  cv.setTextSize(size);
  cv.setTextColor(color);
  cv.setCursor(x - OX, y - OY);
  cv.print(s);
}

void text(const String &s, int cx, int cy, int size, uint16_t color) {
  write(s, cx - (int)s.length() * 3 * size, cy - 4 * size, size, color);
}

// mix a colour into one pixel, for smooth corners
void blend(int x, int y, uint16_t c, float a) {
  if (x < 0 || y < 0 || x >= PW || y >= PH) return;
  uint16_t b = cv.getPixel(x, y);
  int r = (c >> 11) * a + (b >> 11) * (1 - a);
  int g = ((c >> 5) & 63) * a + ((b >> 5) & 63) * (1 - a);
  int bl = (c & 31) * a + (b & 31) * (1 - a);
  cv.drawPixel(x, y, (r << 11) | (g << 5) | bl);
}

void fill(int x, int y, int w, int h, int r, uint16_t c) {
  x -= OX;
  y -= OY;
  if (r < 2) { cv.fillRect(x, y, w, h, c); return; }
  cv.fillRect(x + r, y, w - 2 * r, h, c);
  cv.fillRect(x, y + r, r, h - 2 * r, c);
  cv.fillRect(x + w - r, y + r, r, h - 2 * r, c);
  for (int j = 0; j < r; j++)
    for (int i = 0; i < r; i++) {
      float a = r - hypotf(r - i - 0.5f, r - j - 0.5f) + 0.5f;
      if (a <= 0) continue;
      if (a > 1) a = 1;
      blend(x + i, y + j, c, a);
      blend(x + w - 1 - i, y + j, c, a);
      blend(x + i, y + h - 1 - j, c, a);
      blend(x + w - 1 - i, y + h - 1 - j, c, a);
    }
}

void button(int x, int y, int w, int h, uint16_t bg, const String &s,
            int size = 2, int r = 0, uint16_t fg = GREY) {
  fill(x, y, w, h, r, bg);
  text(s, x + w / 2, y + h / 2, size, fg);
}

void resetIcon(int x, int y) {
  x -= OX;
  y -= OY;
  cv.drawCircle(x, y, 7, RED);
  cv.drawCircle(x, y, 6, RED);
  cv.fillRect(x + 1, y - 8, 8, 7, KEY);
  cv.fillTriangle(x, y - 10, x, y - 3, x + 6, y - 7, RED);
}

void sidebar() {
  tft.setTextSize(1);
  tft.setTextColor(GREY);
  for (int i = 0; i < 3; i++) {
    tft.fillRect(3, 4 + 78 * i, 59, 76, i == page ? KEY : NAVY);
    tft.setCursor(32 - strlen(MENU[i]) * 3, 38 + 78 * i);
    tft.print(MENU[i]);
  }
}

void keypad() {
  for (int i = 0; i < 12; i++)
    button(73 + 60 * (i % 3), ROWS[i / 3], 50, 28, KEY, KEYS[i], 2, 12);
}

String posText(long p) { return "at " + String(p / spm, 2) + " mm"; }

// redraws only the position line, so the motor keeps running
void showPos(long p) {
  String s = posText(p);
  live.fillScreen(LIGHT);
  live.setTextSize(2);
  live.setTextColor(DARK);
  live.setCursor(80 - s.length() * 6, 1);
  live.print(s);
  tft.drawRGBBitmap(78, 60, live.getBuffer(), 160, 18);
}

void findList() {
  found = 0;
  for (int i = 0; i < COUNT; i++)
    if (ITEMS[i].group & (1 << group)) list[found++] = i;
}

int maxScroll() { return max(0, 48 * found - 195); }

void drawCalibrate() {
  fill(75, 15, 167, 70, 10, LIGHT);
  text(entry + " mm", 158, 36, 3, DARK);
  text(posText(pos), 158, 68, 2, DARK);
  button(252, 15, 62, 32, ORANGE, "home", 2, 0, NAVY);
  keypad();
  button(263, 96, 51, 28, GREEN, "up", 2, 0, NAVY);
  button(263, 131, 51, 28, KEY, "1mm");
  button(263, 166, 51, 28, KEY, "10mm");
  button(263, 203, 51, 28, RED, "down", 2, 0, NAVY);
}

void drawSettings() {
  if (view == 0) {
    for (int i = 0; i < 4; i++)
      button(75, 10 + 49 * i, 233, 44, KEY, GROUPS[i], 2, 12);
    button(222, 208, 86, 24, RED, armed ? "tap again" : "reset all", 1, 10, NAVY);
  } else if (view == 1) {
    for (int r = 0; r < found; r++) {
      int i = list[r], y = 44 + 48 * r - scroll;
      if (y > 237 || y + 44 < 40) continue;
      String v = value(i) + " " + ITEMS[i].unit;
      v.trim();
      fill(70, y, 240, 44, 10, KEY);
      write(ITEMS[i].name, 78, y + 18, 1, GREY);
      write(v, 302 - 6 * v.length(), changed(i) ? y + 8 : y + 18, 1, GREEN);
      if (changed(i)) resetIcon(294, y + 31);
    }
    if (maxScroll() > 0) {
      int h = 193 * 193 / (48 * found);
      fill(313, 42 + (long)scroll * (193 - h) / maxScroll(), 3, h, 0, GREY);
    }
    fill(65, 3, 253, 37, 0, NAVY);
    text(GROUPS[group], 158, 21, 2, ORANGE);
    button(258, 8, 54, 26, ORANGE, "back", 1, 0, NAVY);
  } else {
    fill(75, 15, 167, 70, 10, LIGHT);
    text(ITEMS[item].name, 158, 24, 1, DARK);
    text(edit, 158, 48, 3, DARK);
    text(String(ITEMS[item].unit) + "  default " + ITEMS[item].def, 158, 74, 1, DARK);
    button(252, 15, 62, 32, ORANGE, "back", 2, 0, NAVY);
    keypad();
    button(263, 96, 51, 28, GREEN, "save", 2, 0, NAVY);
    button(263, 131, 51, 28, RED, "reset", 1, 0, NAVY);
  }
}

void render() {
  cv.fillScreen(NAVY);
  if (page == 1) drawCalibrate();
  if (page == 2) drawSettings();
  tft.drawRGBBitmap(OX, OY, cv.getBuffer(), PW, PH);
}

void stepOnce(long done) {
  long d = max(1200L, 3000L - done * 20);
  digitalWrite(STEP, HIGH);
  delayMicroseconds(d);
  digitalWrite(STEP, LOW);
  delayMicroseconds(d);
}

void moveSteps(long target) {
  if (target == 0) return;
  digitalWrite(EN, LOW);
  digitalWrite(DIR, target > 0);
  long n = labs(target), done = 0, way = target > 0 ? 1 : -1;
  bool released = false;
  while (done < n) {
    stepOnce(done);
    done++;
    if (done % 40 == 0) showPos(pos + way * done);
    if (done % 100 == 0) {
      bool t = ts.touched();
      if (!t) released = true;
      else if (released) break;
    }
  }
  pos += way * done;
  render();
}

bool stillTouched() {
  if (ts.touched()) return true;
  delay(30);
  return ts.touched();
}

void jog(int way) {
  unsigned long t0 = millis();
  while (millis() - t0 < 350) {
    if (!stillTouched()) {
      moveSteps(way * lround(entry.toFloat() * spm));
      return;
    }
    delay(10);
  }
  digitalWrite(EN, LOW);
  digitalWrite(DIR, way > 0);
  long done = 0;
  int gone = 0;
  while (gone < 3) {
    stepOnce(done);
    done++;
    if (done % 40 == 0) showPos(pos + way * done);
    if (done % 20 == 0) gone = ts.touched() ? 0 : gone + 1;
  }
  pos += way * done;
  render();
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

void tapSettings(int x, int y) {
  if (view == 0) {
    if (in(x, y, 222, 208, 86, 24)) {
      if (armed)
        for (int i = 0; i < COUNT; i++) resetItem(i);
      armed = !armed;
    } else {
      armed = false;
      for (int i = 0; i < 4; i++)
        if (in(x, y, 75, 10 + 49 * i, 233, 44)) {
          group = i; scroll = 0; view = 1; findList();
        }
    }
  } else if (view == 1) {
    if (y < 40) {
      if (x >= 250) view = 0;
    } else {
      for (int r = 0; r < found; r++) {
        int top = 44 + 48 * r - scroll;
        if (in(x, y, 70, top, 240, 44)) {
          int i = list[r];
          if (x >= 270 && y >= top + 18 && changed(i)) resetItem(i);
          else { item = i; edit = value(i); fresh = true; view = 2; }
          break;
        }
      }
    }
  } else {
    int k = keyAt(x, y);
    if (k >= 0) typeKey(edit, KEYS[k][0]);
    else if (in(x, y, 252, 15, 62, 32)) view = 1;
    else if (in(x, y, 263, 131, 51, 28)) { resetItem(item); edit = value(item); fresh = true; }
    else if (in(x, y, 263, 96, 51, 28)) {
      if (edit.length()) prefs.putString(keyOf(item).c_str(), edit);
      view = 1;
    } else return;
  }
  loadSteps();
  render();
}

void tap(int x, int y) {
  for (int i = 0; i < 3; i++)
    if (in(x, y, 3, 4 + 78 * i, 59, 76)) {
      page = i; view = 0; fresh = true; armed = false;
      if (page != 1) digitalWrite(EN, HIGH);
      sidebar();
      render();
      return;
    }
  if (page == 2) { tapSettings(x, y); return; }
  if (page != 1) return;
  int k = keyAt(x, y);
  if (k >= 0) {
    typeKey(entry, KEYS[k][0]);
    if (entry.toFloat() > 200) entry = "200";
  }
  else if (in(x, y, 252, 15, 62, 32)) { moveSteps(-pos); return; }
  else if (in(x, y, 263, 131, 51, 28)) { entry = "1"; fresh = true; }
  else if (in(x, y, 263, 166, 51, 28)) { entry = "10"; fresh = true; }
  else return;
  prefs.putString("d", entry);
  render();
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
  loadSteps();
  SPI.begin(37, 36, 35, -1);
  tft.begin(SPI_SPEED);
  tft.setRotation(1);
  uint8_t mode = FLIP ? 0x80 : 0x40;
  tft.sendCommand(ILI9341_MADCTL, &mode, 1);
  tft.setTextWrap(false);
  cv.setTextWrap(false);
  live.setTextWrap(false);
  ts.begin();
  ts.setRotation(1);
  tft.fillScreen(BG);
  sidebar();
  render();
  WiFi.softAP("BirdPen", "12345678");
  server.on("/", home);
  server.on("/update", HTTP_POST, finish, upload);
  server.begin();
}

void loop() {
  server.handleClient();
  if (ts.touched()) {
    TS_Point p = ts.getPoint();
    int x = constrain(map(p.y, 300, 3800, 319, 0), 0, 319);
    int y = constrain(map(p.x, 300, 3800, 0, 239), 0, 239);
    if (FLIP) { x = 319 - x; y = 239 - y; }
    if (TOUCH_REVERSE) y = 239 - y;
    lastTouch = millis();
    if (!down) {
      down = true; dragged = false; used = false;
      sx = x; sy = y; startScroll = scroll;
      if (page == 1 && (in(x, y, 263, 96, 51, 28) || in(x, y, 263, 203, 51, 28))) {
        used = true;
        jog(y < 160 ? 1 : -1);
      }
    } else if (page == 2 && view == 1) {
      if (abs(y - sy) > 10) dragged = true;
      int next = constrain(startScroll + sy - y, 0, maxScroll());
      if (dragged && abs(next - scroll) >= 4) { scroll = next; render(); }
    }
  } else if (down && millis() - lastTouch > 60) {
    down = false;
    if (!dragged && !used) tap(sx, sy);
  }
  delay(2);
}
// end
