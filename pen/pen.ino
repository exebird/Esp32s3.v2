#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>

const int STEP = 39, DIR = 40, EN = 41;
WebServer server(80);
bool updating = false;
int phase = -1;

void home() {
  server.send(200, "text/html",
    "<meta name=viewport content='width=device-width'>"
    "<form method=post action=/update enctype='multipart/form-data'>"
    "<input type=file name=f> <button>Upload code</button></form>");
}

void upload() {
  HTTPUpload &u = server.upload();
  if (u.status == UPLOAD_FILE_START) {
    updating = true;
    noTone(STEP);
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
  pinMode(DIR, OUTPUT);
  pinMode(EN, OUTPUT);
  digitalWrite(EN, LOW);  // driver on
  WiFi.softAP("BirdPen", "12345678");
  server.on("/", home);
  server.on("/update", HTTP_POST, finish, upload);
  server.begin();
}

void loop() {
  server.handleClient();
  int now = (millis() / 2000) % 4;
  if (updating || now == phase) return;
  phase = now;
  if (phase == 0 || phase == 2) {
    digitalWrite(DIR, phase == 0);
    tone(STEP, 200);  // steps per second
  } else {
    noTone(STEP);
  }
}
// end
