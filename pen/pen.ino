// Libraries: lvgl 9.x, Adafruit_ILI9341, XPT2046_Touchscreen, FastAccelStepper
// lv_conf.h: LV_COLOR_DEPTH 16, LV_FONT_MONTSERRAT_12 1, LV_FONT_MONTSERRAT_16 1
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <SPI.h>
#include <Adafruit_ILI9341.h>
#include <XPT2046_Touchscreen.h>
#include <FastAccelStepper.h>
#include <lvgl.h>

const int STEP = 39, DIR = 40, EN = 41;
const bool FLIP = false;           // true if picture is upside down
const bool TOUCH_REVERSE = false;  // true if top/bottom taps are swapped

const float STEPS_PER_MM = 400.0f; // CHECK THIS for your motor and screw
const float MIN_MM = -200.0f;      // travel limits, measured from power-on
const float MAX_MM = 200.0f;
const uint32_t SPEED_HZ = 300;     // steps per second, same as old code
const uint32_t ACCEL = 1000;

Adafruit_ILI9341 tft(21, 48, 47);  // CS, DC, RESET
XPT2046_Touchscreen ts(38);
WebServer server(80);
FastAccelStepperEngine engine;
FastAccelStepper *stepper = nullptr;

static uint8_t drawBuf[320 * 24 * 2];
static lv_obj_t *calPage, *valueLabel, *menuBtn[3], *btn1mm, *btn10mm;
static float targetMm = 0;
static float stepMm = 1;
static char entry[8] = "";

// ---------- Motor ----------
static void showValue() {
  char text[16];
  if (entry[0]) snprintf(text, sizeof(text), "%s mm", entry);
  else snprintf(text, sizeof(text), "%.2f mm", targetMm);
  lv_label_set_text(valueLabel, text);
}

static void moveToMm(float mm) {
  targetMm = constrain(mm, MIN_MM, MAX_MM);
  entry[0] = '\0';
  if (stepper) {
    digitalWrite(EN, LOW);
    stepper->moveTo(lroundf(targetMm * STEPS_PER_MM));
  }
  showValue();
}

static void stopMotor() {
  if (stepper && stepper->isRunning()) {
    int32_t pos = stepper->getCurrentPosition();
    stepper->forceStopAndNewPosition(pos);
    targetMm = pos / STEPS_PER_MM;
  }
  digitalWrite(EN, HIGH);  // motor off
}

// ---------- Button actions ----------
static void onKey(lv_event_t *e) {
  char k = *(const char *)lv_event_get_user_data(e);
  size_t n = strlen(entry);
  if (k == 'x') {                       // backspace
    if (n) entry[n - 1] = '\0';
  } else if (n < 6) {
    char *dot = strchr(entry, '.');
    if (k == '.') {
      if (dot) return;
      if (!n) entry[n++] = '0';
    } else if (dot && strlen(dot) > 2) {
      return;                           // max 2 decimals
    }
    entry[n] = k;
    entry[n + 1] = '\0';
  }
  showValue();
}

static void onGo(lv_event_t *) { if (entry[0]) moveToMm(atof(entry)); }
static void onHome(lv_event_t *) { moveToMm(0); }
static void onUp(lv_event_t *) { moveToMm(targetMm + stepMm); }
static void onDown(lv_event_t *) { moveToMm(targetMm - stepMm); }

static void selectStep(float mm) {
  stepMm = mm;
  lv_obj_set_style_bg_color(btn1mm, lv_color_hex(mm == 1 ? 0x3D5AFE : 0x152861), 0);
  lv_obj_set_style_bg_color(btn10mm, lv_color_hex(mm == 10 ? 0x3D5AFE : 0x152861), 0);
}
static void on1mm(lv_event_t *) { selectStep(1); }
static void on10mm(lv_event_t *) { selectStep(10); }

static void selectPage(int page) {      // 0 print, 1 calibrate, 2 settings
  if (page == 1) {
    lv_obj_remove_flag(calPage, LV_OBJ_FLAG_HIDDEN);
  } else {
    stopMotor();
    entry[0] = '\0';
    showValue();
    lv_obj_add_flag(calPage, LV_OBJ_FLAG_HIDDEN);
  }
  for (int i = 0; i < 3; i++)
    lv_obj_set_style_bg_color(menuBtn[i], lv_color_hex(i == page ? 0x152861 : 0x040C2F), 0);
}
static void onMenu(lv_event_t *e) { selectPage((int)(intptr_t)lv_event_get_user_data(e)); }

// ---------- UI ----------
static lv_obj_t *makeButton(lv_obj_t *parent, const char *text, int x, int y, int w, int h,
                            uint32_t color, int radius, lv_event_cb_t cb, void *data = nullptr) {
  lv_obj_t *b = lv_button_create(parent);
  lv_obj_set_pos(b, x, y);
  lv_obj_set_size(b, w, h);
  lv_obj_set_style_radius(b, radius, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(color), 0);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, data);
  lv_obj_t *l = lv_label_create(b);
  lv_obj_set_style_text_font(l, &lv_font_montserrat_12, 0);
  lv_label_set_text(l, text);
  lv_obj_center(l);
  return b;
}

static lv_obj_t *makeBox(lv_obj_t *parent, int x, int y) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, 253, 234);
  lv_obj_set_style_bg_color(o, lv_color_hex(0x040C2F), 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_radius(o, 0, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}

static void buildUI() {
  lv_obj_t *scr = lv_screen_active();
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x424242), 0);

  const char *names[3] = {"print", "calibrate", "settings"};
  for (int i = 0; i < 3; i++)
    menuBtn[i] = makeButton(scr, names[i], 3, 4 + i * 78, 59, 76, 0x040C2F, 0,
                            onMenu, (void *)(intptr_t)i);

  lv_obj_t *panel = makeBox(scr, 65, 3);  // always visible
  calPage = makeBox(panel, 0, 0);         // calibration only

  // White value box: tap it to move to the typed number
  lv_obj_t *value = makeButton(calPage, "", 10, 12, 167, 70, 0xEEE7E7, 3, onGo);
  valueLabel = lv_obj_get_child(value, 0);
  lv_obj_set_style_text_font(valueLabel, &lv_font_montserrat_16, 0);
  lv_obj_set_style_text_color(valueLabel, lv_color_hex(0x424242), 0);

  makeButton(calPage, "home", 187, 12, 62, 32, 0xFF8200, 0, onHome);

  static const char keys[] = "1234567890.x";
  static const char *labels[12] = {"1","2","3","4","5","6","7","8","9","0",".","x"};
  const int rowY[4] = {93, 128, 163, 200};
  for (int i = 0; i < 12; i++)
    makeButton(calPage, labels[i], 8 + (i % 3) * 60, rowY[i / 3], 50, 28, 0x152861, 6,
               onKey, (void *)&keys[i]);

  makeButton(calPage, "up", 198, 93, 51, 28, 0x8BC34A, 0, onUp);
  btn1mm = makeButton(calPage, "1mm", 198, 128, 51, 28, 0x152861, 0, on1mm);
  btn10mm = makeButton(calPage, "10mm", 198, 163, 51, 28, 0x152861, 0, on10mm);
  makeButton(calPage, "down", 198, 200, 51, 28, 0xF44336, 0, onDown);

  selectStep(1);
  showValue();
  selectPage(1);
}

// ---------- Display and touch ----------
static uint32_t tickMs() { return millis(); }

static void flushDisplay(lv_display_t *d, const lv_area_t *a, uint8_t *px) {
  uint32_t w = lv_area_get_width(a), h = lv_area_get_height(a);
  tft.startWrite();
  tft.setAddrWindow(a->x1, a->y1, w, h);
  tft.writePixels((uint16_t *)px, w * h);
  tft.endWrite();
  lv_display_flush_ready(d);
}

static void readTouch(lv_indev_t *, lv_indev_data_t *data) {
  static unsigned long lastTouch = 0;
  static bool held = false;
  static int x = 0, y = 0;
  if (ts.touched()) {
    TS_Point p = ts.getPoint();
    x = constrain(map(p.y, 300, 3800, 319, 0), 0, 319);
    y = constrain(map(p.x, 300, 3800, 0, 239), 0, 239);
    if (FLIP) { x = 319 - x; y = 239 - y; }
    if (TOUCH_REVERSE) y = 239 - y;
    held = true;
    lastTouch = millis();
  } else if (millis() - lastTouch > 60) {
    held = false;
  }
  data->point.x = x;
  data->point.y = y;
  data->state = held ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

// ---------- Wi-Fi code upload ----------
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

  SPI.begin(37, 36, 35, -1);
  tft.begin(8000000);
  tft.setRotation(1);
  uint8_t mode = FLIP ? 0x80 : 0x40;
  tft.sendCommand(ILI9341_MADCTL, &mode, 1);
  ts.begin();
  ts.setRotation(1);

  engine.init();
  stepper = engine.stepperConnectToPin(STEP);
  if (stepper) {
    stepper->setDirectionPin(DIR);  // HIGH = up, as before
    stepper->setSpeedInHz(SPEED_HZ);
    stepper->setAcceleration(ACCEL);
  }

  lv_init();
  lv_tick_set_cb(tickMs);
  lv_display_t *disp = lv_display_create(320, 240);
  lv_display_set_flush_cb(disp, flushDisplay);
  lv_display_set_buffers(disp, drawBuf, nullptr, sizeof(drawBuf), LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_indev_t *indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, readTouch);
  buildUI();

  WiFi.softAP("BirdPen", "12345678");
  server.on("/", home);
  server.on("/update", HTTP_POST, finish, upload);
  server.begin();
}

void loop() {
  server.handleClient();
  lv_timer_handler();
  delay(2);
}
