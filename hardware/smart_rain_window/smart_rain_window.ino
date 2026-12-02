/**
 * ============================================================================
 *  SMART RAIN & WINDOW MONITORING  --  ESP32 firmware
 *  Student name(s): ______________________   (fill in before submission)
 * ============================================================================
 *  Sensors  : Raindrop sensor module (analog output AO)
 *  Actuators: SG90 servo (model window), onboard LED = "raining" indicator
 *  Cloud    : Firebase Realtime Database  (devices/rain_module/...)
 *
 *  Architecture (same pattern as the garage module):
 *    - loop()       (core 1): ADC sampling, rain decision, smooth servo motion.
 *                             millis() only -- no delay() in the control path.
 *    - cloudTask()  (core 0): WiFi (re)connection + every Firebase request.
 *    Shared data is exchanged through small structs guarded by a spin-lock.
 *
 *  Firebase layout (dashboard keys `isRaining` / `roofClosed` are preserved):
 *    devices/rain_module/
 *      sensors/   rainRaw, rainPercent, isRaining, sensorOk          (ESP32 -> cloud)
 *      status/    windowState, closedByRain, mode, lastSeen, ip, rssi,
 *                 uptimeSec, wifiReconnects, fw                       (ESP32 -> cloud)
 *      alerts/    active, message                                     (ESP32 -> cloud)
 *      commands/  mode ("auto"|"manual"), roofClosed (bool)           (app -> ESP32)
 *      settings/  rainThresholdPercent, autoReopen, reopenDelaySec    (app -> ESP32)
 *
 *  Libraries (Library Manager):
 *    - "Firebase Arduino Client Library for ESP8266 and ESP32"  (Mobizt)  v4.4.x
 *    - "ESP32Servo"                                              (Kevin Harrington) v3.x
 *  Board: "ESP32 Dev Module" (Arduino-ESP32 core 3.x)
 * ============================================================================
 */

#include <WiFi.h>
#include <ESP32Servo.h>
#include <Firebase_ESP_Client.h>
#include <addons/TokenHelper.h>

#include "secrets.h"        // copy secrets.example.h -> secrets.h
#include "rain_logic.h"     // pure decision logic (unit tested on PC)

// ----------------------------------------------------------------------------
// 1. PIN CONFIGURATION
// ----------------------------------------------------------------------------
//  Raindrop module  VCC -> 3.3V   (NOT 5V: keeps AO within the ESP32 ADC range)
//  Raindrop module  GND -> GND
//  Raindrop module  AO  -> GPIO34  (ADC1 channel: ADC2 pins stop working when WiFi is on)
//  Servo            signal -> GPIO19 , red -> 5V (VIN) , brown -> GND (common ground!)
//  Indicator LED    GPIO2 (onboard LED)
static const uint8_t PIN_RAIN_AO = 34;
static const uint8_t PIN_SERVO   = 19;
static const uint8_t PIN_LED     = 2;

// ----------------------------------------------------------------------------
// 2. TUNABLE CONSTANTS (calibration & servo geometry)
// ----------------------------------------------------------------------------
// Calibrate once: read "rainRaw" in the serial monitor with a DRY sensor, then
// with the plate covered in water, and put those two numbers here.
static const int      RAIN_DRY_RAW          = 4095;  // dry plate  -> ADC close to max
static const int      RAIN_WET_RAW          = 1200;  // wet plate  -> lower ADC value
static const int      RAIN_FAULT_RAW        = 20;    // ~0 V = unpowered / shorted module
static const uint8_t  RAIN_AVG_SAMPLES      = 8;
static const uint32_t RAIN_SAMPLE_MS        = 50;
static const uint16_t RAIN_FAULT_SAMPLES    = 20;    // consecutive samples (1 s)

static const int      WINDOW_OPEN_DEG       = 90;
static const int      WINDOW_CLOSED_DEG     = 0;
static const uint32_t SERVO_STEP_PERIOD_MS  = 15;

static const uint32_t WIFI_RETRY_MS         = 10000;
static const uint32_t CMD_POLL_MS           = 1000;   // commands read period (reaction < ~2 s)
static const uint32_t SETTINGS_POLL_MS      = 4000;
static const uint32_t PUSH_MIN_MS           = 500;
static const uint32_t PUSH_HEARTBEAT_MS     = 2000;

static const char*    FW_VERSION            = "rain-1.0.0";
static const char*    BASE_PATH             = "/devices/rain_module";

// ----------------------------------------------------------------------------
// 3. SHARED STATE between loop() and cloudTask()
// ----------------------------------------------------------------------------
struct Telemetry {            // loop() -> cloud
  int   rainRaw       = 4095;
  float rainPercent   = 0.0f;
  bool  isRaining     = false;
  bool  sensorOk      = true;
  bool  windowClosed  = false;
  bool  closedByRain  = false;
  bool  manualMode    = false;
};
struct CloudInputs {          // cloud -> loop()
  bool         manualMode   = false;   // commands/mode == "manual"
  bool         roofClosed   = false;   // commands/roofClosed
  RainSettings settings;               // settings/*
};
static Telemetry   gTelemetry;
static CloudInputs gInputs;
static volatile uint32_t gWifiReconnects = 0;
static portMUX_TYPE gMux = portMUX_INITIALIZER_UNLOCKED;

static Telemetry readTelemetry() {
  portENTER_CRITICAL(&gMux);
  Telemetry t = gTelemetry;
  portEXIT_CRITICAL(&gMux);
  return t;
}
static void writeTelemetry(const Telemetry& t) {
  portENTER_CRITICAL(&gMux);
  gTelemetry = t;
  portEXIT_CRITICAL(&gMux);
}
static CloudInputs readInputs() {
  portENTER_CRITICAL(&gMux);
  CloudInputs c = gInputs;
  portEXIT_CRITICAL(&gMux);
  return c;
}
static void writeInputs(const CloudInputs& c) {
  portENTER_CRITICAL(&gMux);
  gInputs = c;
  portEXIT_CRITICAL(&gMux);
}

// ----------------------------------------------------------------------------
// 4. RAIN SENSOR (non-blocking moving average + fault detection)
// ----------------------------------------------------------------------------
class RainSensor {
 public:
  void begin() {
    pinMode(PIN_RAIN_AO, INPUT);
    analogSetPinAttenuation(PIN_RAIN_AO, ADC_11db);   // full 0..3.3 V range
    analogReadResolution(12);
  }

  void update(uint32_t now) {
    if (now - _lastMs < RAIN_SAMPLE_MS) return;
    _lastMs = now;
    const int raw = analogRead(PIN_RAIN_AO);

    if (raw <= RAIN_FAULT_RAW) {
      if (_faults < 65535) _faults++;
    } else {
      _faults = 0;
    }
    if (!_primed) {                       // fill the window on the first sample
      for (uint8_t i = 0; i < RAIN_AVG_SAMPLES; i++) _buf[i] = raw;
      _sum = (uint32_t)raw * RAIN_AVG_SAMPLES;
      _primed = true;
    } else {
      _sum = _sum - _buf[_idx] + raw;
      _buf[_idx] = raw;
      _idx = (_idx + 1) % RAIN_AVG_SAMPLES;
    }
  }

  int   raw() const { return _primed ? (int)(_sum / RAIN_AVG_SAMPLES) : RAIN_DRY_RAW; }
  float wetnessPercent() const { return rainWetnessPercent(raw(), RAIN_DRY_RAW, RAIN_WET_RAW); }
  bool  ok() const { return _faults < RAIN_FAULT_SAMPLES; }

 private:
  uint16_t _buf[RAIN_AVG_SAMPLES] = {0};
  uint32_t _sum = 0, _lastMs = 0;
  uint16_t _faults = 0;
  uint8_t  _idx = 0;
  bool     _primed = false;
};

// ----------------------------------------------------------------------------
// 5. SMOOTH, NON-BLOCKING SERVO  (the "window")
// ----------------------------------------------------------------------------
class SmoothServo {
 public:
  void begin(uint8_t pin, int startDeg) {
    _servo.setPeriodHertz(50);
    _servo.attach(pin, 500, 2400);
    _cur = _target = startDeg;
    _servo.write(_cur);
  }
  void setTarget(int deg) { _target = deg; }
  void update(uint32_t now) {
    if (_cur == _target || now - _lastStepMs < SERVO_STEP_PERIOD_MS) return;
    _lastStepMs = now;
    _cur += (_target > _cur) ? 1 : -1;
    _servo.write(_cur);
  }
 private:
  Servo    _servo;
  int      _cur = 0, _target = 0;
  uint32_t _lastStepMs = 0;
};

// ----------------------------------------------------------------------------
// 6. GLOBAL OBJECTS
// ----------------------------------------------------------------------------
static RainSensor     rainSensor;
static SmoothServo    windowServo;
static RainController controller;

static FirebaseData   fbdo;
static FirebaseAuth   fbAuth;
static FirebaseConfig fbConfig;

// ----------------------------------------------------------------------------
// 7. CLOUD TASK  (WiFi + Firebase) -- runs on core 0
// ----------------------------------------------------------------------------
static void wifiBeginNow() {
  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

/** Reads commands/ and applies them. Missing keys are created with defaults. */
static void pullCommands() {
  const String path = String(BASE_PATH) + "/commands";
  if (!Firebase.RTDB.getJSON(&fbdo, path.c_str())) {
    Serial.printf("[FB] read commands failed: %s\n", fbdo.errorReason().c_str());
    return;
  }
  FirebaseJson &json = fbdo.jsonObject();
  FirebaseJsonData d;
  FirebaseJson seed;
  bool needSeed = false;
  CloudInputs in = readInputs();

  if (json.get(d, "mode") && d.success) in.manualMode = (d.stringValue == "manual");
  else { seed.set("mode", "auto"); needSeed = true; }

  if (json.get(d, "roofClosed") && d.success) in.roofClosed = d.boolValue;
  else { seed.set("roofClosed", false); needSeed = true; }

  writeInputs(in);
  if (needSeed) {
    Firebase.RTDB.updateNode(&fbdo, path.c_str(), &seed);
    Serial.println("[FB] seeded default commands");
  }
}

/** Reads settings/ (automation rules). Missing keys are created with defaults. */
static void pullSettings() {
  const String path = String(BASE_PATH) + "/settings";
  if (!Firebase.RTDB.getJSON(&fbdo, path.c_str())) {
    Serial.printf("[FB] read settings failed: %s\n", fbdo.errorReason().c_str());
    return;
  }
  FirebaseJson &json = fbdo.jsonObject();
  FirebaseJsonData d;
  FirebaseJson seed;
  bool needSeed = false;
  CloudInputs in = readInputs();
  RainSettings def;

  if (json.get(d, "rainThresholdPercent") && d.success) {
    int v = d.intValue;
    in.settings.rainThresholdPercent = (uint8_t)(v < 1 ? 1 : (v > 100 ? 100 : v));
  } else { seed.set("rainThresholdPercent", (int)def.rainThresholdPercent); needSeed = true; }

  if (json.get(d, "autoReopen") && d.success) in.settings.autoReopen = d.boolValue;
  else { seed.set("autoReopen", def.autoReopen); needSeed = true; }

  if (json.get(d, "reopenDelaySec") && d.success) in.settings.reopenDelaySec = (uint16_t)d.intValue;
  else { seed.set("reopenDelaySec", (int)def.reopenDelaySec); needSeed = true; }

  writeInputs(in);
  if (needSeed) {
    Firebase.RTDB.updateNode(&fbdo, path.c_str(), &seed);
    Serial.println("[FB] seeded default settings");
  }
  Serial.printf("[CFG] threshold=%u%% autoReopen=%d reopenDelay=%us\n",
                in.settings.rainThresholdPercent, in.settings.autoReopen, in.settings.reopenDelaySec);
}

/** Publishes sensors + status + alert in ONE request. */
static bool pushTelemetry(const Telemetry& t) {
  FirebaseJson json;
  json.set("sensors/rainRaw", t.rainRaw);
  json.set("sensors/rainPercent", (double)((int)(t.rainPercent + 0.5f)));
  json.set("sensors/isRaining", t.isRaining);
  json.set("sensors/sensorOk", t.sensorOk);

  json.set("status/windowState", t.windowClosed ? "CLOSED" : "OPEN");
  json.set("status/closedByRain", t.closedByRain);
  json.set("status/mode", t.manualMode ? "manual" : "auto");
  json.set("status/lastSeen/.sv", "timestamp");           // server time (ms), no NTP needed
  json.set("status/ip", WiFi.localIP().toString());
  json.set("status/rssi", WiFi.RSSI());
  json.set("status/uptimeSec", (int)(millis() / 1000));
  json.set("status/wifiReconnects", (int)gWifiReconnects);
  json.set("status/fw", FW_VERSION);

  // Critical alert for the app
  bool alertActive = false;
  const char *msg = "";
  if (!t.sensorOk) {
    alertActive = true;
    msg = "Rain sensor not responding - check wiring";
  } else if (t.isRaining) {
    alertActive = true;
    msg = t.windowClosed ? "Rain detected - window closed" : "Rain detected - window is still OPEN";
  }
  json.set("alerts/active", alertActive);
  json.set("alerts/message", msg);

  if (!Firebase.RTDB.updateNode(&fbdo, BASE_PATH, &json)) {
    Serial.printf("[FB] push failed: %s\n", fbdo.errorReason().c_str());
    return false;
  }
  return true;
}

static void cloudTask(void *) {
  bool     wasConnected = false, everConnected = false, fbStarted = false;
  uint32_t lastWifiTry = 0, lastCmd = 0, lastSettings = 0, lastPush = 0;
  Telemetry lastPushed;
  bool havePushed = false;

  for (;;) {
    const uint32_t now = millis();

    // ---- WiFi supervision / reconnection ----
    if (WiFi.status() != WL_CONNECTED) {
      if (wasConnected) {
        Serial.println("[WiFi] connection lost");
        wasConnected = false;
      }
      if (now - lastWifiTry >= WIFI_RETRY_MS) {
        lastWifiTry = now;
        Serial.printf("[WiFi] (re)connecting to \"%s\" ...\n", WIFI_SSID);
        wifiBeginNow();
      }
      vTaskDelay(pdMS_TO_TICKS(250));
      continue;
    }
    if (!wasConnected) {
      wasConnected = true;
      if (everConnected) gWifiReconnects = gWifiReconnects + 1;
      everConnected = true;
      Serial.printf("[WiFi] connected  IP=%s  RSSI=%d dBm  reconnects=%u\n",
                    WiFi.localIP().toString().c_str(), WiFi.RSSI(), (unsigned)gWifiReconnects);
    }

    // ---- Firebase start (once; the library refreshes the token itself) ----
    if (!fbStarted) {
      fbConfig.api_key = FIREBASE_API_KEY;
      fbConfig.database_url = FIREBASE_DB_URL;
      fbAuth.user.email = FIREBASE_USER_EMAIL;
      fbAuth.user.password = FIREBASE_USER_PASSWORD;
      fbConfig.token_status_callback = tokenStatusCallback;
      fbConfig.timeout.serverResponse = 5000;
      fbdo.setBSSLBufferSize(4096, 1024);
      fbdo.setResponseSize(2048);
      Firebase.reconnectNetwork(true);
      Firebase.begin(&fbConfig, &fbAuth);
      fbStarted = true;
      Serial.println("[FB] signing in ...");
    }
    if (!Firebase.ready()) {
      vTaskDelay(pdMS_TO_TICKS(250));
      continue;
    }

    // ---- periodic work ----
    if (lastSettings == 0 || now - lastSettings >= SETTINGS_POLL_MS) {
      lastSettings = now;
      pullSettings();
    }
    if (lastCmd == 0 || now - lastCmd >= CMD_POLL_MS) {
      lastCmd = now;
      pullCommands();
    }

    const Telemetry t = readTelemetry();
    const bool changed = !havePushed || t.isRaining != lastPushed.isRaining ||
                         t.windowClosed != lastPushed.windowClosed ||
                         t.sensorOk != lastPushed.sensorOk || t.manualMode != lastPushed.manualMode ||
                         t.closedByRain != lastPushed.closedByRain;
    if ((changed && now - lastPush >= PUSH_MIN_MS) || now - lastPush >= PUSH_HEARTBEAT_MS) {
      if (pushTelemetry(t)) {
        lastPushed = t;
        havePushed = true;
      }
      lastPush = now;
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

// ----------------------------------------------------------------------------
// 8. ARDUINO ENTRY POINTS
// ----------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(300);  // setup() only: lets the serial monitor attach
  Serial.printf("\n=== Smart Rain & Window %s ===\n", FW_VERSION);

  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW);
  rainSensor.begin();
  windowServo.begin(PIN_SERVO, WINDOW_OPEN_DEG);    // window starts open (controller.closed = false)

  WiFi.mode(WIFI_STA);
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("[WiFi] connecting to \"%s\" ...\n", WIFI_SSID);

  xTaskCreatePinnedToCore(cloudTask, "cloud", 16384, nullptr, 1, nullptr, 0);
}

void loop() {
  const uint32_t now = millis();

  rainSensor.update(now);

  const CloudInputs in = readInputs();
  controller.update(now, rainSensor.ok(), rainSensor.wetnessPercent(),
                    in.manualMode, in.roofClosed, in.settings);

  windowServo.setTarget(controller.windowClosed() ? WINDOW_CLOSED_DEG : WINDOW_OPEN_DEG);
  windowServo.update(now);
  digitalWrite(PIN_LED, controller.raining() ? HIGH : LOW);

  Telemetry t;
  t.rainRaw      = rainSensor.raw();
  t.rainPercent  = rainSensor.wetnessPercent();
  t.isRaining    = controller.raining();
  t.sensorOk     = rainSensor.ok();
  t.windowClosed = controller.windowClosed();
  t.closedByRain = controller.closedByRain();
  t.manualMode   = in.manualMode;
  writeTelemetry(t);

  // Serial debug: once per second, plus immediately on every state change.
  static uint32_t lastLog = 0;
  static bool prevRain = false, prevClosed = false, prevOk = true;
  if (now - lastLog >= 1000 || prevRain != t.isRaining || prevClosed != t.windowClosed || prevOk != t.sensorOk) {
    lastLog = now;
    prevRain = t.isRaining; prevClosed = t.windowClosed; prevOk = t.sensorOk;
    Serial.printf("[RAIN] raw=%d wet=%.0f%% raining=%d window=%s mode=%s sensor=%s wifi=%s\n",
                  t.rainRaw, t.rainPercent, t.isRaining, t.windowClosed ? "CLOSED" : "OPEN",
                  t.manualMode ? "manual" : "auto", t.sensorOk ? "ok" : "FAULT",
                  WiFi.status() == WL_CONNECTED ? "up" : "DOWN");
  }
}
