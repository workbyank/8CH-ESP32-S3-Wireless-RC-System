// 8CH nRF24 RX - ESP32 / ESP32-S3 (TX ke bilkul same radio settings) + output smoothing
#include <Arduino.h>
#include <SPI.h>
#include <nRF24L01.h>
#include <RF24.h>

#if !defined(ESP_ARDUINO_VERSION_MAJOR) || (ESP_ARDUINO_VERSION_MAJOR < 3)
#error "ESP32 Arduino core 3.x chahiye (Boards Manager -> esp32 by Espressif, 3.0.0 ya upar)"
#endif

// ===== SETTINGS (TX ke bilkul same) =====
#define DEBUG         1
#define RF_CH         108
#define RF_RATE       RF24_1MBPS
#define RF_PA         RF24_PA_HIGH
#define USE_ACK       1
#define FAILSAFE_MS   1000       // itni der signal na aaye to failsafe
#define SMOOTH_ALPHA  0.30f      // 0.1 = bahut smooth (lag), 0.3 = balanced, 1.0 = smoothing band
// ========================================

// ===== PIN MAP =====
#ifdef CONFIG_IDF_TARGET_ESP32S3
  // ESP32-S3
  #define PIN_SCK   12
  #define PIN_MISO  13
  #define PIN_MOSI  11
  #define PIN_CSN   10
  #define PIN_CE    14
  static const uint8_t SERVO_PIN[8] = {1, 2, 4, 5, 6, 7, 15, 16};
#else
  // Normal ESP32 (Dev board). CH1 roll, CH2 pitch, CH3 throttle, CH4 yaw, CH5 aux1, CH6 aux2, CH7 aux3, CH8 aux4
  #define PIN_SCK   18
  #define PIN_MISO  19
  #define PIN_MOSI  23
  #define PIN_CSN   5
  #define PIN_CE    4
  static const uint8_t SERVO_PIN[8] = {13, 27, 16, 17, 21, 22, 25, 26};
#endif
// ===================

#define SERVO_FREQ  50
#define SERVO_BITS  14

const byte addr[6] = "00001";     // TX ke same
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

unsigned long lastRecvTime = 0;
unsigned long packetCount = 0, ppsCount = 0;
unsigned int pps = 0;
bool everReceived = false;

// smooth output (microseconds): roll, pitch, throttle, yaw, aux1, aux2
static float outUs[6] = {1500, 1500, 1000, 1500, 1000, 1000};

void ResetData() {
  data.throttle = 0;
  data.roll = 127;
  data.pitch = 127;
  data.yaw = 127;
  data.aux1 = 0;
  data.aux2 = 0;
  data.aux3 = 0;
  data.aux4 = 0;
}

static inline float byteToUs(byte v) {
  return 1000.0f + (float)v * (1000.0f / 255.0f);
}

static void servoWriteUs(uint8_t ch, float us) {
  if (us < 1000.0f) us = 1000.0f;
  if (us > 2000.0f) us = 2000.0f;
  uint32_t duty = (uint32_t)(us * (float)(1UL << SERVO_BITS) / 20000.0f + 0.5f);
  ledcWrite(SERVO_PIN[ch], duty);
}

// instant = true: smoothing nahi, seedha target (failsafe / boot)
static void applyOutputs(bool instant) {
  float tgt[6] = {
    byteToUs(data.roll), byteToUs(data.pitch), byteToUs(data.throttle),
    byteToUs(data.yaw),  byteToUs(data.aux1),  byteToUs(data.aux2)
  };
  for (int i = 0; i < 6; i++) {
    if (instant) outUs[i] = tgt[i];
    else         outUs[i] += (tgt[i] - outUs[i]) * SMOOTH_ALPHA;
    servoWriteUs(i, outUs[i]);
  }
  servoWriteUs(6, data.aux3 ? 2000.0f : 1000.0f);
  servoWriteUs(7, data.aux4 ? 2000.0f : 1000.0f);
}

#if DEBUG
static void printNrf() {
  if (!radio.isChipConnected()) {
    Serial.println(F("NRF: NOT CONNECTED (wiring / 3.3V / capacitor check karo)"));
  } else if (radio.getChannel() != RF_CH || radio.getDataRate() != RF_RATE) {
    Serial.println(F("NRF: chip mila par settings galat (power check karo)"));
  } else {
    Serial.println(F("NRF: CONNECTED, OK"));
  }
}
#endif

void setup() {
#if DEBUG
  Serial.begin(115200);
#if defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxTimeoutMs(0);          // USB na juda ho to bhi loop na ruke
#endif
  delay(500);
  Serial.println(F("\n=== 8CH nRF24 RX (ESP32) ==="));
#endif

  ResetData();

  // Servo/ESC outputs (LEDC, 50 Hz) aur turant safe values
  for (int i = 0; i < 8; i++) ledcAttach(SERVO_PIN[i], SERVO_FREQ, SERVO_BITS);
  applyOutputs(true);

  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, PIN_CSN);
  bool started = radio.begin(&SPI);
  radio.setChannel(RF_CH);
  radio.setDataRate(RF_RATE);
  radio.setPALevel(RF_PA);
  radio.setPayloadSize(sizeof(Signal));
#if USE_ACK
  radio.setAutoAck(true);
  radio.setRetries(5, 15);
#else
  radio.setAutoAck(false);
#endif
  radio.openReadingPipe(1, addr);
  radio.startListening();

#if DEBUG
  if (!started) Serial.println(F("NRF: NOT CONNECTED (begin fail)"));
  else          printNrf();
  Serial.println(F("Transmitter ON karo...\n"));
#endif
}

void loop() {
  unsigned long now = millis();

  // ---- Receive ----
  while (radio.available()) {
    radio.read(&data, sizeof(Signal));
    lastRecvTime = now;
    everReceived = true;
    packetCount++;
    ppsCount++;
  }

  bool signalLost = (now - lastRecvTime > FAILSAFE_MS);
  if (signalLost) ResetData();               // failsafe

  // ---- Outputs (har 10 ms) ----
  static unsigned long lastApply = 0;
  if (now - lastApply >= 10) {
    lastApply += 10;
    if (now - lastApply >= 10) lastApply = now;
    applyOutputs(signalLost);                // failsafe me smoothing nahi, seedha safe value
  }

#if DEBUG
  static unsigned long lastPps = 0;
  if (now - lastPps >= 1000) {
    lastPps = now;
    pps = ppsCount;
    ppsCount = 0;
  }

  static unsigned long lastPrint = 0;
  if (now - lastPrint >= 500) {
    lastPrint = now;
    if (signalLost) {
      Serial.print(everReceived ? F("SIGNAL: LOST (failsafe)") : F("SIGNAL: NOT RECEIVED YET"));
    } else {
      Serial.printf("SIGNAL: RECEIVING %u pkt/s", pps);
    }
    Serial.printf(" | total:%lu | age:%lums || CH1:%u CH2:%u CH3:%u CH4:%u CH5:%u CH6:%u CH7:%u CH8:%u\n",
                  packetCount, now - lastRecvTime,
                  (unsigned)data.roll, (unsigned)data.pitch, (unsigned)data.throttle, (unsigned)data.yaw,
                  (unsigned)data.aux1, (unsigned)data.aux2, (unsigned)data.aux3, (unsigned)data.aux4);
  }

  static unsigned long lastNrf = 0;
  if (now - lastNrf >= 3000) {
    lastNrf = now;
    printNrf();
  }
#endif

  delay(1);
}