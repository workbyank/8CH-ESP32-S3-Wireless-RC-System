// 8CH nRF24 TX - ESP32-S3 + Trims (OLED / RGB / buzzer / ARM lock nahi)
// Pins = ESP32S3_TX.ino ki wiring. Radio protocol = RX ke bilkul same.
#include <Arduino.h>
#include <SPI.h>
#include <nRF24L01.h>
#include <RF24.h>
#include <Preferences.h>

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
#define PIN_SW_ARM 16            // CH8 (aux4), ab normal switch
// ===== RADIO PINS =====
#define PIN_SCK    12
#define PIN_MISO   13
#define PIN_MOSI   11
#define PIN_CSN    10
#define PIN_CE     14
// ===== TRIM BUTTONS (doosra sira GND) =====
// T1 roll+, T2 roll-, T3 pitch+, T4 pitch-, T5 yaw+, T6 yaw-
static const uint8_t TRIM_PIN[6] = {18, 21, 47, 39, 40, 41};
#define TRIM_STEP_COUNTS 40      // ek step = itne ADC counts (12-bit)
#define TRIM_MAX_STEPS   15      // +/- limit

// Switch: Arduino jaisa raw value (khula = 1, GND se juda = 0). Ulta chahiye to 1 karo.
#define SW_INVERT        0

// Reverse flags: THR, YAW, ROLL, PITCH, POT_L, POT_R
static const bool CH_REVERSE[6] = {false, false, false, false, false, false};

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
static unsigned long okCount = 0, failCount = 0;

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

  Serial.println("CAL: sticks CENTER me chhod do (3 sec)...");
  delay(3000);
  for (int n = 0; n < 100; n++) {
    for (int i = 0; i < 6; i++) sum[i] += readAdcAvg(i, ADC_OVERSAMPLE);
    delay(10);
  }
  for (int i = 0; i < 6; i++) { cen[i] = (int16_t)(sum[i] / 100); mn[i] = cen[i]; mx[i] = cen[i]; }

  Serial.println("CAL: ab saare sticks aur dono pot poore extreme tak ghumao (10 sec)...");
  unsigned long t0 = millis();
  while (millis() - t0 < 10000) {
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
  } else {
    Serial.println("CAL: FAIL (stick ki range chhoti rahi). Purani values rakhi hain.");
  }
  for (int i = 0; i < 6; i++) filt[i] = (float)readAdcAvg(i, 8);
}

static void serialService() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == 'c' || c == 'C') pendingCal = true;
    else if (c == 's' || c == 'S') showCal();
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
  Serial.println(F("\n=== 8CH nRF24 TX (ESP32-S3) + Trims ==="));
  Serial.println(F("Commands: c = calibration, s = values, r = trim reset"));
#endif

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);
  for (int i = 0; i < 6; i++) pinMode(AIN_PIN[i], INPUT);
  loadStorage();

  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, PIN_CSN);
  bool started = radio.begin(&SPI);
  radio.setChannel(RF_CH);
  radio.setDataRate(RF_RATE);
  radio.setPALevel(RF_PA);
  radio.setPayloadSize(sizeof(Signal));
#if USE_ACK
  radio.setAutoAck(true);
  radio.setRetries(2,3);
#else
  radio.setAutoAck(false);
#endif
  radio.openWritingPipe(addr);
  radio.stopListening();
  ResetData();

#if DEBUG
  if (!started) Serial.println(F("NRF: NOT CONNECTED (begin fail)"));
  else          printNrf();
  Serial.printf("Trim: roll=%+d pitch=%+d yaw=%+d\n", trimSteps[2], trimSteps[3], trimSteps[1]);
#endif

  for (int i = 0; i < 6; i++) filt[i] = (float)readAdcAvg(i, 16);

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

#if DEBUG
  static uint32_t lastPrint = 0;
  if (now - lastPrint >= 300) {
    lastPrint = now;
    Serial.printf("THR:%3u YAW:%3u ROLL:%3u PITCH:%3u POT1:%3u POT2:%3u SW1:%u SW2:%u | TRIM R:%+d P:%+d Y:%+d\n",
                  (unsigned)data.throttle, (unsigned)data.yaw, (unsigned)data.roll, (unsigned)data.pitch,
                  (unsigned)data.aux1, (unsigned)data.aux2, (unsigned)data.aux3, (unsigned)data.aux4,
                  trimSteps[2], trimSteps[3], trimSteps[1]);
  }

  static uint32_t lastStat = 0;
  if (now - lastStat >= 2000) {
    lastStat = now;
    printNrf();
#if USE_ACK
    Serial.printf("LINK: ACK OK=%lu  FAIL=%lu\n", okCount, failCount);
    okCount = failCount = 0;
#endif
  }
#endif

  delay(1);
}