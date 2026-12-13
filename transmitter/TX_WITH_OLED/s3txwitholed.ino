// 8CH nRF24 TX - ESP32-S3 + Trims + OLED "Pro" UI (Design By Ankit)
// Pins = ESP32S3_TX.ino ki wiring. Radio protocol = RX ke bilkul same.
#include <Arduino.h>
#include <SPI.h>
#include <nRF24L01.h>
#include <RF24.h>
#include <Preferences.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ===== SETTINGS (RX ke bilkul same) =====
#define DEBUG    1
#define RF_CH    108
#define RF_RATE  RF24_1MBPS
#define RF_PA    RF24_PA_HIGH
#define USE_ACK  1
// ========================================

// ===== STICK / SWITCH PINS =====
#define PIN_THR    4
#define PIN_YAW    5
#define PIN_ROLL   1
#define PIN_PITCH  2
#define PIN_POT_L  6
#define PIN_POT_R  7
#define PIN_SW_AUX 15            // CH7 (aux3)
#define PIN_SW_ARM 16            // CH8 (aux4), normal switch
// ===== RADIO PINS =====
#define PIN_SCK    12
#define PIN_MISO   13
#define PIN_MOSI   11
#define PIN_CSN    10
#define PIN_CE     14
// ===== OLED (I2C) =====
#define PIN_SDA    8
#define PIN_SCL    9
// ===== TRIM BUTTONS (doosra sira GND) =====
// T1 roll+, T2 roll-, T3 pitch+, T4 pitch-, T5 yaw+, T6 yaw-
static const uint8_t TRIM_PIN[6] = {18, 21, 47, 39, 40, 41};
#define TRIM_STEP_COUNTS 40      // ek step = itne ADC counts (12-bit)
#define TRIM_MAX_STEPS   15      // +/- limit

// Switch: Arduino jaisa raw value (khula = 1, GND se juda = 0). Ulta chahiye to 1 karo.
#define SW_INVERT        0

// Reverse flags: THR, YAW, ROLL, PITCH, POT_L, POT_R
static const bool CH_REVERSE[6] = {false, false, false, false, false, false};

// OLED me dot ki direction ulti dikhe to sirf screen ke liye flip karo (output nahi badlega)
#define UI_FLIP_YAW    0
#define UI_FLIP_ROLL   0
#define UI_FLIP_PITCH  0

#define ADC_OVERSAMPLE     4
#define ALPHA_STICK        0.20f
#define ALPHA_THROTTLE     0.35f
#define ALPHA_POT          0.12f
#define ALPHA_FAST_COUNTS  150.0f
#define CAL_MARGIN         40
#define DEADBAND           0.03f   // roll/pitch/yaw
#define EXPO               0.20f   // roll/pitch/yaw (0 = seedha)

const byte addr[6] = "00001";
RF24 radio(PIN_CE, PIN_CSN);

struct Signal {
  byte throttle;
  byte pitch;
  byte roll;
  byte yaw;
  byte aux1;
  byte aux2;
  byte aux3;
  byte aux4;
};
Signal data;

// Calibration
#define CAL_MAGIC 0x43414C31UL
typedef struct { uint32_t magic; int16_t mn[6]; int16_t cen[6]; int16_t mx[6]; } Calib;
static Calib CAL = {CAL_MAGIC, {100, 100, 100, 100, 100, 100}, {2048, 2048, 2048, 2048, 2048, 2048}, {4000, 4000, 4000, 4000, 4000, 4000}};
static bool calLoaded = false;
static bool pendingCal = false;

// Trim steps, index = channel index (1 = yaw, 2 = roll, 3 = pitch)
static int8_t trimSteps[6] = {0, 0, 0, 0, 0, 0};
static bool trimDirty = false;
static uint32_t lastTrimChange = 0;

static const uint8_t AIN_PIN[6] = {PIN_THR, PIN_YAW, PIN_ROLL, PIN_PITCH, PIN_POT_L, PIN_POT_R};
static float filt[6];

// ---- Link statistics (har 1 sec) ----
static unsigned long okCount = 0, failCount = 0;
static unsigned int winOk = 0, winFail = 0;
static int quality = -1;               // -1 = abhi pata nahi
static bool nrfOk = true;

// ---- Flight timer (throttle ~5% se upar hone par chalta hai) ----
static uint32_t flightMs = 0;

// ---- OLED / UI ----
#define OLED_W 128
#define OLED_H 64
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static Adafruit_SSD1306 display(OLED_W, OLED_H, &Wire, -1);
static bool oledOk = false;
static bool splashRadioOk = true;

enum { ST_NRF_ERR, ST_WAIT, ST_LOST, ST_NOACK, ST_WEAK, ST_GOOD };

typedef struct {
  Signal s;
  int8_t tR, tP, tY;
  int q;
  uint8_t st;
  uint16_t sent;
  uint16_t fail;
  uint16_t flight;      // seconds
} UiState;
static UiState ui;
static char uiMsg[28] = "";
static uint32_t uiMsgUntil = 0;

static void setUiMsg(const char* m, uint32_t ms) {
  portENTER_CRITICAL(&mux);
  strncpy(uiMsg, m, sizeof uiMsg - 1);
  uiMsg[sizeof uiMsg - 1] = 0;
  uiMsgUntil = millis() + ms;
  portEXIT_CRITICAL(&mux);
}

// ---------------- Storage ----------------
static void loadStorage() {
  Preferences p;
  p.begin("rctx", false);
  Calib c;
  if (p.getBytes("cal", &c, sizeof c) == sizeof c && c.magic == CAL_MAGIC) { CAL = c; calLoaded = true; }
  int8_t t[6];
  if (p.getBytes("trim", t, 6) == 6) {
    bool ok = true;
    for (int i = 0; i < 6; i++) if (t[i] < -TRIM_MAX_STEPS || t[i] > TRIM_MAX_STEPS) ok = false;
    if (ok) memcpy(trimSteps, t, 6);
  }
  p.end();
}
static void saveCal() {
  Preferences p;
  p.begin("rctx", false);
  CAL.magic = CAL_MAGIC;
  p.putBytes("cal", &CAL, sizeof CAL);
  p.end();
}
static void saveTrim() {
  Preferences p;
  p.begin("rctx", false);
  p.putBytes("trim", trimSteps, 6);
  p.end();
}

// ---------------- Inputs ----------------
static byte readSwitch(uint8_t pin) {
  byte v = (digitalRead(pin) != 0) ? 1 : 0;
#if SW_INVERT
  v = v ? 0 : 1;
#endif
  return v;
}

static int readAdcAvg(int i, int n) {
  uint32_t a = 0;
  for (int k = 0; k < n; k++) a += analogRead(AIN_PIN[i]);
  return (int)(a / n);
}

static void readAnalogFiltered() {
  for (int i = 0; i < 6; i++) {
    float raw = (float)readAdcAvg(i, ADC_OVERSAMPLE);
    float base = (i == 0) ? ALPHA_THROTTLE : ((i < 4) ? ALPHA_STICK : ALPHA_POT);
    float d = raw - filt[i];
    float a = base + fabsf(d) / ALPHA_FAST_COUNTS;
    if (a > 0.9f) a = 0.9f;
    filt[i] += a * d;
  }
}

// stick position -1.0 .. +1.0 (calibration + trim ke hisaab se)
static float stickNorm(int i) {
  float x = filt[i];
  float c = (float)CAL.cen[i];
  if (i >= 1 && i <= 3) c -= (float)trimSteps[i] * TRIM_STEP_COUNTS * (CH_REVERSE[i] ? -1.0f : 1.0f);
  float v;
  if (x >= c) { float s = (float)CAL.mx[i] - c; v = (s > 20.0f) ? (x - c) / s : 0.0f; }
  else        { float s = c - (float)CAL.mn[i]; v = (s > 20.0f) ? (x - c) / s : 0.0f; }
  if (v > 1.0f)  v = 1.0f;
  if (v < -1.0f) v = -1.0f;
  return v;
}

// roll / pitch / yaw / throttle -> 0..255
static byte shapeStick(int i) {
  float v = stickNorm(i);
  if (CH_REVERSE[i]) v = -v;
  if (i == 0) {                       // throttle: stick center/neeche = 0, upar = 255
    if (v < 0.0f) v = 0.0f;
    return (byte)lroundf(v * 255.0f);
  }
  float av = fabsf(v);
  if (av <= DEADBAND) v = 0.0f;
  else v = ((v > 0.0f) ? 1.0f : -1.0f) * ((av - DEADBAND) / (1.0f - DEADBAND));
  v = (1.0f - EXPO) * v + EXPO * v * v * v;
  return (byte)lroundf(127.5f + v * 127.5f);
}

// pot -> 0..255
static byte shapePot(int i) {
  float s = (float)CAL.mx[i] - (float)CAL.mn[i];
  float v = (s > 100.0f) ? ((filt[i] - (float)CAL.mn[i]) / s) : 0.5f;
  if (v < 0.0f) v = 0.0f;
  if (v > 1.0f) v = 1.0f;
  if (v < 0.01f) v = 0.0f; else if (v > 0.99f) v = 1.0f;
  if (CH_REVERSE[i]) v = 1.0f - v;
  return (byte)lroundf(v * 255.0f);
}

static void buildChannels() {
  data.throttle = shapeStick(0);
  data.yaw      = shapeStick(1);
  data.roll     = shapeStick(2);
  data.pitch    = shapeStick(3);
  data.aux1     = shapePot(4);
  data.aux2     = shapePot(5);
  data.aux3     = readSwitch(PIN_SW_AUX);
  data.aux4     = readSwitch(PIN_SW_ARM);
}

static void ResetData() {
  data.throttle = 0;
  data.pitch = 127;
  data.roll = 127;
  data.yaw = 127;
  data.aux1 = 0;
  data.aux2 = 0;
  data.aux3 = 0;
  data.aux4 = 0;
}

// ---------------- Link state ----------------
static byte currentState() {
  if (!nrfOk) return ST_NRF_ERR;
#if !USE_ACK
  return ST_NOACK;
#else
  if (quality < 0)   return ST_WAIT;
  if (quality == 0)  return ST_LOST;
  if (quality < 70)  return ST_WEAK;
  return ST_GOOD;
#endif
}

// ================= OLED drawing =================
static void drawSplash(int p, bool radioOk) {
  display.clearDisplay();
  display.drawRoundRect(0, 0, 128, 64, 6, SSD1306_WHITE);
  display.setTextColor(SSD1306_WHITE);

  display.setTextSize(1);
  display.setCursor(37, 7);
  display.print("DESIGN BY");

  // ANKIT: letter by letter "pop"
  const char* name = "ANKIT";
  int n = p / 12;
  if (n > 5) n = 5;
  display.setTextSize(3);
  for (int i = 0; i < n; i++) {
    display.setCursor(19 + i * 18, 19);
    display.print(name[i]);
  }

  display.setTextSize(1);
  display.setCursor(16, 47);
  display.print("8CH 2.4GHZ RC TX");

  if (p < 100) {
    display.drawRect(14, 56, 100, 5, SSD1306_WHITE);
    display.fillRect(15, 57, map(p, 0, 100, 0, 98), 3, SSD1306_WHITE);
  } else {
    const char* s = radioOk ? "RADIO OK" : "RADIO ERROR";
    display.setCursor((128 - (int)strlen(s) * 6) / 2, 54);
    display.print(s);
  }
}

static void showSplash() {
  for (int p = 0; p <= 100; p += 4) {
    drawSplash(p, splashRadioOk);
    display.display();
    delay(40);
  }
  delay(700);
}

static void drawMsg(const char* m) {
  display.clearDisplay();
  display.drawRoundRect(0, 0, 128, 64, 6, SSD1306_WHITE);
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(31, 9);
  display.print("CALIBRATION");
  display.drawFastHLine(8, 21, 112, SSD1306_WHITE);
  int w = (int)strlen(m) * 6;
  display.setCursor((128 - w) / 2, 35);
  display.print(m);
}

// stick box: nx, ny = -1..+1 (ny + = upar), crosshair + moving dot
static void drawStickBox(int bx, int by, int s, float nx, float ny) {
  display.drawRect(bx, by, s, s, SSD1306_WHITE);
  int cx = bx + s / 2, cy = by + s / 2;
  for (int i = 3; i < s - 3; i += 3) {                 // dotted crosshair
    display.drawPixel(bx + i, cy, SSD1306_WHITE);
    display.drawPixel(cx, by + i, SSD1306_WHITE);
  }
  int r = s / 2 - 5;
  int px = cx + (int)lroundf(nx * r);
  int py = cy - (int)lroundf(ny * r);
  display.fillCircle(px, py, 2, SSD1306_WHITE);
  display.drawCircle(px, py, 3, SSD1306_WHITE);
}

static void drawTrimH(int x, int y, int w, int8_t t) {   // horizontal trim bar
  display.drawFastHLine(x, y + 1, w, SSD1306_WHITE);
  display.drawFastVLine(x + w / 2, y, 3, SSD1306_WHITE);
  int mx = x + w / 2 + (int)lroundf((float)t * (w / 2 - 2) / TRIM_MAX_STEPS);
  display.fillRect(mx - 1, y, 3, 3, SSD1306_WHITE);
}
static void drawTrimV(int x, int y, int h, int8_t t) {   // vertical trim bar
  display.drawFastVLine(x + 1, y, h, SSD1306_WHITE);
  display.drawFastHLine(x, y + h / 2, 3, SSD1306_WHITE);
  int my = y + h / 2 - (int)lroundf((float)t * (h / 2 - 2) / TRIM_MAX_STEPS);
  display.fillRect(x, my - 1, 3, 3, SSD1306_WHITE);
}

static void drawMain(const UiState& u) {
  char b[24];
  display.clearDisplay();
  display.setTextSize(1);

  // ---------- Header ----------
  display.fillRect(0, 0, 128, 10, SSD1306_WHITE);
  display.setTextColor(SSD1306_BLACK);
  display.setCursor(2, 1);
  display.print("ANKIT");
  snprintf(b, sizeof b, "%02u:%02u", (unsigned)(u.flight / 60), (unsigned)(u.flight % 60));
  display.setCursor(46, 1);
  display.print(b);

  const char* t;
  switch (u.st) {
    case ST_NRF_ERR: t = "NRF!"; break;
    case ST_WAIT:    t = "WAIT"; break;
    case ST_LOST:    t = "LOST"; break;
    case ST_NOACK:   snprintf(b, sizeof b, "%u/s", (unsigned)u.sent); t = b; break;
    default:         snprintf(b, sizeof b, "%d%%", u.q); t = b;
  }
  display.setCursor(110 - (int)strlen(t) * 6, 1);
  display.print(t);

  byte n = 0;
  if (u.st == ST_GOOD)      n = (u.q >= 90) ? 4 : 3;
  else if (u.st == ST_WEAK) n = (u.q >= 40) ? 2 : 1;
  for (byte i = 0; i < 4; i++) {                       // signal bars
    int h = 2 + i * 2;
    if (i < n) display.fillRect(114 + i * 3, 9 - h, 2, h, SSD1306_BLACK);
    else       display.drawPixel(114 + i * 3, 8, SSD1306_BLACK);
  }
  display.setTextColor(SSD1306_WHITE);

  // ---------- Throttle bar (vertical, left) ----------
  int thrPct = (int)u.s.throttle * 100 / 255;
  display.drawRect(0, 13, 10, 36, SSD1306_WHITE);
  int h = (int)u.s.throttle * 32 / 255;
  if (h > 0) display.fillRect(2, 47 - h, 6, h, SSD1306_WHITE);
  for (int k = 1; k <= 3; k++)                          // 25 / 50 / 75 % ticks
    display.drawFastHLine(2, 47 - 8 * k, 6, SSD1306_INVERSE);

  // ---------- Stick boxes ----------
  float nyaw   = ((float)u.s.yaw   - 127.5f) / 127.5f;
  float nroll  = ((float)u.s.roll  - 127.5f) / 127.5f;
  float npitch = ((float)u.s.pitch - 127.5f) / 127.5f;
#if UI_FLIP_YAW
  nyaw = -nyaw;
#endif
#if UI_FLIP_ROLL
  nroll = -nroll;
#endif
#if UI_FLIP_PITCH
  npitch = -npitch;
#endif
  drawStickBox(12, 13, 36, nyaw, (float)u.s.throttle / 255.0f);   // left: yaw + throttle
  drawStickBox(80, 13, 36, nroll, npitch);                         // right: roll + pitch

  // ---------- Trim bars ----------
  drawTrimH(12, 51, 36, u.tY);     // yaw trim
  drawTrimH(80, 51, 36, u.tR);     // roll trim
  drawTrimV(118, 13, 36, u.tP);    // pitch trim

  // ---------- Center column: throttle % + aux bars ----------
  display.setCursor(50, 14);
  display.print("THR");
  snprintf(b, sizeof b, "%d%%", thrPct);
  display.setCursor(50, 24);
  display.print(b);

  display.setCursor(50, 35); display.print("A1");
  display.drawRect(64, 34, 14, 7, SSD1306_WHITE);
  display.fillRect(65, 35, map(u.s.aux1, 0, 255, 0, 12), 5, SSD1306_WHITE);
  display.setCursor(50, 44); display.print("A2");
  display.drawRect(64, 43, 14, 7, SSD1306_WHITE);
  display.fillRect(65, 44, map(u.s.aux2, 0, 255, 0, 12), 5, SSD1306_WHITE);

  // ---------- Bottom row: switches + packet rate ----------
  display.setCursor(0, 56);  display.print("S1");
  if (u.s.aux3) display.fillRect(14, 56, 8, 7, SSD1306_WHITE); else display.drawRect(14, 56, 8, 7, SSD1306_WHITE);
  display.setCursor(27, 56); display.print("S2");
  if (u.s.aux4) display.fillRect(41, 56, 8, 7, SSD1306_WHITE); else display.drawRect(41, 56, 8, 7, SSD1306_WHITE);

  snprintf(b, sizeof b, "%u/s F%u", (unsigned)u.sent, (unsigned)u.fail);
  display.setCursor(126 - (int)strlen(b) * 6, 56);
  display.print(b);
}

static void displayTask(void*) {
  for (;;) {
    UiState u;
    char m[28];
    bool showMsg;
    portENTER_CRITICAL(&mux);
    u = ui;
    memcpy(m, uiMsg, sizeof m);
    showMsg = (uiMsgUntil != 0) && ((int32_t)(millis() - uiMsgUntil) < 0);
    portEXIT_CRITICAL(&mux);
    m[sizeof m - 1] = 0;

    if (showMsg) drawMsg(m);
    else         drawMain(u);
    display.display();
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

static void publishUi(uint32_t now, bool force) {
  static uint32_t last = 0;
  if (!force && (now - last) < 40) return;
  last = now;
  UiState u;
  u.s = data;
  u.tR = trimSteps[2]; u.tP = trimSteps[3]; u.tY = trimSteps[1];
  u.q = quality;
  u.st = currentState();
  u.sent = (uint16_t)(winOk + winFail);
  u.fail = (uint16_t)winFail;
  uint32_t fs = flightMs / 1000UL;
  u.flight = (uint16_t)(fs > 5999UL ? 5999UL : fs);
  portENTER_CRITICAL(&mux);
  ui = u;
  portEXIT_CRITICAL(&mux);
}

// ---------------- Trims ----------------
static void handleTrims(uint32_t now) {
  static uint32_t lastT = 0;
  static const int8_t CH_OF[6] = {2, 2, 3, 3, 1, 1};     // roll, roll, pitch, pitch, yaw, yaw
  static const int8_t DIR[6]   = {1, -1, 1, -1, 1, -1};

  if (now - lastT >= 130) {
    for (int b = 0; b < 6; b++) {
      if (digitalRead(TRIM_PIN[b]) == LOW) {
        int ch = CH_OF[b];
        int nv = trimSteps[ch] + DIR[b];
        if (nv >= -TRIM_MAX_STEPS && nv <= TRIM_MAX_STEPS) {
          trimSteps[ch] = (int8_t)nv;
          lastT = now;
          trimDirty = true;
          lastTrimChange = now;
#if DEBUG
          Serial.printf("TRIM roll:%+d pitch:%+d yaw:%+d\n", trimSteps[2], trimSteps[3], trimSteps[1]);
#endif
        }
        break;                                              // ek time pe ek button
      }
    }
  }
  if (trimDirty && now - lastTrimChange > 800) {            // buttons chhodne ke baad ek baar save
    saveTrim();
    trimDirty = false;
  }
}

// ---------------- Calibration (blocking, radio chup rehta hai) ----------------
static void showCal() {
  const char* nm[6] = {"THR", "YAW", "ROLL", "PITCH", "POT_L", "POT_R"};
  Serial.printf("Calibration %s\n", calLoaded ? "loaded" : "NOT DONE (defaults)");
  for (int i = 0; i < 6; i++)
    Serial.printf("  %-5s min=%d cen=%d max=%d raw=%.0f\n", nm[i], CAL.mn[i], CAL.cen[i], CAL.mx[i], filt[i]);
  Serial.printf("Trim: roll=%+d pitch=%+d yaw=%+d\n", trimSteps[2], trimSteps[3], trimSteps[1]);
}

static void runCalibration() {
  int16_t cen[6], mn[6], mx[6];
  long sum[6] = {0, 0, 0, 0, 0, 0};
  char m[28];

  Serial.println("CAL: sticks CENTER me chhod do (3 sec)...");
  for (int s = 3; s >= 1; s--) {
    snprintf(m, sizeof m, "CENTER STICKS %d", s);
    setUiMsg(m, 1500);
    delay(1000);
  }
  setUiMsg("HOLD CENTER...", 1500);
  for (int n = 0; n < 100; n++) {
    for (int i = 0; i < 6; i++) sum[i] += readAdcAvg(i, ADC_OVERSAMPLE);
    delay(10);
  }
  for (int i = 0; i < 6; i++) { cen[i] = (int16_t)(sum[i] / 100); mn[i] = cen[i]; mx[i] = cen[i]; }

  Serial.println("CAL: ab saare sticks aur dono pot poore extreme tak ghumao (10 sec)...");
  unsigned long t0 = millis();
  int lastSec = -1;
  while (millis() - t0 < 10000) {
    int sec = 10 - (int)((millis() - t0) / 1000);
    if (sec != lastSec) {
      lastSec = sec;
      snprintf(m, sizeof m, "MOVE ALL LIMITS %d", sec);
      setUiMsg(m, 1500);
    }
    for (int i = 0; i < 6; i++) {
      int16_t v = (int16_t)readAdcAvg(i, ADC_OVERSAMPLE);
      if (v < mn[i]) mn[i] = v;
      if (v > mx[i]) mx[i] = v;
    }
    delay(2);
  }

  Calib c;
  c.magic = CAL_MAGIC;
  bool ok = true;
  for (int i = 0; i < 6; i++) {
    if (i < 4) {
      if (!(mn[i] < cen[i] - 400 && mx[i] > cen[i] + 400)) ok = false;
      c.cen[i] = cen[i];
      c.mn[i] = (int16_t)(mn[i] + CAL_MARGIN);
      c.mx[i] = (int16_t)(mx[i] - CAL_MARGIN);
    } else {
      if ((mx[i] - mn[i]) >= 1000) { c.mn[i] = (int16_t)(mn[i] + CAL_MARGIN); c.mx[i] = (int16_t)(mx[i] - CAL_MARGIN); }
      else { c.mn[i] = CAL.mn[i]; c.mx[i] = CAL.mx[i]; }   // pot hila hi nahi: purani value
      c.cen[i] = (int16_t)((c.mn[i] + c.mx[i]) / 2);
    }
  }
  if (ok) {
    CAL = c; calLoaded = true; saveCal();
    Serial.println("CAL: SAVED.");
    setUiMsg("CAL SAVED", 2500);
  } else {
    Serial.println("CAL: FAIL (stick ki range chhoti rahi). Purani values rakhi hain.");
    setUiMsg("CAL FAIL - OLD KEPT", 2500);
  }
  for (int i = 0; i < 6; i++) filt[i] = (float)readAdcAvg(i, 8);
}

static void serialService() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == 'c' || c == 'C') pendingCal = true;
    else if (c == 's' || c == 'S') showCal();
    else if (c == 't' || c == 'T') { flightMs = 0; Serial.println("Flight timer reset."); }
    else if (c == 'r' || c == 'R') {
      memset(trimSteps, 0, sizeof trimSteps);
      saveTrim();
      Serial.println("Trim reset: roll=0 pitch=0 yaw=0");
    }
  }
}

#if DEBUG
static void printNrf() {
  if (!radio.isChipConnected()) {
    Serial.println(F("NRF: NOT CONNECTED (wiring / 3.3V / capacitor check karo)"));
  } else if (radio.getChannel() != RF_CH || radio.getDataRate() != RF_RATE) {
    Serial.println(F("NRF: chip mila par settings galat"));
  } else {
    Serial.println(F("NRF: CONNECTED, OK"));
  }
}
#endif

void setup() {
  pinMode(PIN_SW_AUX, INPUT_PULLUP);
  pinMode(PIN_SW_ARM, INPUT_PULLUP);
  for (int i = 0; i < 6; i++) pinMode(TRIM_PIN[i], INPUT_PULLUP);

#if DEBUG
  Serial.begin(115200);
#if defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxTimeoutMs(0);          // USB laptop se na juda ho to bhi loop na ruke
#endif
  delay(500);
  Serial.println(F("\n=== 8CH nRF24 TX (ESP32-S3) + Trims + OLED ==="));
  Serial.println(F("Commands: c = calibration, s = values, r = trim reset, t = flight timer reset"));
#endif

  // ---- OLED ----
  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(400000);
  oledOk = display.begin(SSD1306_SWITCHCAPVCC, 0x3C) || display.begin(SSD1306_SWITCHCAPVCC, 0x3D);
#if DEBUG
  if (!oledOk) Serial.println(F("OLED nahi mila (SDA=GPIO8, SCL=GPIO9 check karo). Bina display ke chalega."));
#endif

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);
  for (int i = 0; i < 6; i++) pinMode(AIN_PIN[i], INPUT);
  loadStorage();

  // ---- Radio ----
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, PIN_CSN);
  bool started = radio.begin(&SPI);
  radio.setChannel(RF_CH);
  radio.setDataRate(RF_RATE);
  radio.setPALevel(RF_PA);
  radio.setPayloadSize(sizeof(Signal));
#if USE_ACK
  radio.setAutoAck(true);
  radio.setRetries(2, 3);
#else
  radio.setAutoAck(false);
#endif
  radio.openWritingPipe(addr);
  radio.stopListening();
  ResetData();
  nrfOk = started && radio.isChipConnected();
  splashRadioOk = nrfOk;

#if DEBUG
  if (!started) Serial.println(F("NRF: NOT CONNECTED (begin fail)"));
  else          printNrf();
  Serial.printf("Trim: roll=%+d pitch=%+d yaw=%+d\n", trimSteps[2], trimSteps[3], trimSteps[1]);
#endif

  // ---- Splash: DESIGN BY ANKIT ----
  if (oledOk) showSplash();

  for (int i = 0; i < 6; i++) filt[i] = (float)readAdcAvg(i, 16);
  publishUi(0, true);
  if (oledOk) xTaskCreatePinnedToCore(displayTask, "oled", 6144, NULL, 1, NULL, 0);

  // Boot par dono switch GND se jude ho (dono ON) = calibration
  bool bothOn = (digitalRead(PIN_SW_AUX) == LOW) && (digitalRead(PIN_SW_ARM) == LOW);
  if (bothOn) runCalibration();
#if DEBUG
  if (!calLoaded) Serial.println(F("WARNING: calibration nahi hui. 'c' type karo ya dono switch ON karke boot karo."));
#endif
}

void loop() {
  uint32_t now = millis();

  serialService();
  handleTrims(now);

  if (pendingCal) { pendingCal = false; runCalibration(); }

  // ---- Flight timer: throttle ~5% se upar ho tabhi chalta hai ----
  static uint32_t lastFt = 0;
  uint32_t dtF = now - lastFt;
  lastFt = now;
  if (data.throttle > 13 && dtF < 100) flightMs += dtF;

  // ---- 100 packets/sec (fixed 10 ms ginti) ----
  static uint32_t lastSend = 0;
  if (now - lastSend >= 10) {
    lastSend += 10;
    if (now - lastSend >= 10) lastSend = now;   // der ho gayi (calibration / radio ruka) to resync

    readAnalogFiltered();
    buildChannels();
    bool ok = radio.write(&data, sizeof(Signal));
    if (ok) okCount++; else failCount++;
  }

  // ---- Har 1 sec: link quality + nRF check ----
  static uint32_t lastWin = 0;
  if (now - lastWin >= 1000) {
    lastWin += 1000;
    if (now - lastWin >= 1000) lastWin = now;
    winOk = (unsigned int)okCount;
    winFail = (unsigned int)failCount;
    unsigned long tot = okCount + failCount;
    quality = tot ? (int)(okCount * 100UL / tot) : -1;
    okCount = failCount = 0;
    nrfOk = radio.isChipConnected();
#if DEBUG
    printNrf();
#if USE_ACK
    Serial.printf("LINK: %d%%  sent=%u/s  ACK OK=%u  FAIL=%u\n", quality, winOk + winFail, winOk, winFail);
#endif
#endif
  }

  publishUi(now, false);

#if DEBUG
  static uint32_t lastPrint = 0;
  if (now - lastPrint >= 300) {
    lastPrint = now;
    Serial.printf("THR:%3u YAW:%3u ROLL:%3u PITCH:%3u POT1:%3u POT2:%3u SW1:%u SW2:%u | TRIM R:%+d P:%+d Y:%+d\n",
                  (unsigned)data.throttle, (unsigned)data.yaw, (unsigned)data.roll, (unsigned)data.pitch,
                  (unsigned)data.aux1, (unsigned)data.aux2, (unsigned)data.aux3, (unsigned)data.aux4,
                  trimSteps[2], trimSteps[3], trimSteps[1]);
  }
#endif

  delay(1);
}