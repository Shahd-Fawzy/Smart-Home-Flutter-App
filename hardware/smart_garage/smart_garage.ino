/**
 * ============================================================================
 *  SMART GARAGE / PARKING DOOR  --  ESP32 firmware
 *  Student name(s): ______________________   (fill in before submission)
 * ============================================================================
 *  Sensors  : HC-SR04 ultrasonic (car approaching / garage occupied)
 *  Actuators: SG90 servo (barrier arm), LED indicator
 *  Cloud    : Firebase Realtime Database  (devices/garage_module/...)
 *
 *  Architecture (two FreeRTOS contexts so nothing ever blocks the sensors):
 *    - loop()       (core 1): ultrasonic sampling (interrupt based), decision
 *                             logic, smooth servo motion, LED.  Uses millis()
 *                             only -- there is NO delay() in the control path.
 *    - cloudTask()  (core 0): WiFi (re)connection + all Firebase traffic.
 *                             Network stalls can never freeze the barrier.
 *    The two share data through small structs protected by a spin-lock.
 *
 *  Firebase layout (matches the shared project; keys the dashboard already used
 *  are kept):
 *    devices/garage_module/
 *      sensors/   distanceCm, carDetected, occupied, sensorOk       (ESP32 -> cloud)
 *      status/    gateState, mode, lastSeen, ip, rssi, uptimeSec,
 *                 wifiReconnects, fw                                 (ESP32 -> cloud)
 *      alerts/    active, message                                    (ESP32 -> cloud)
 *      commands/  mode ("auto"|"manual"), gateOpen (bool)            (app -> ESP32)
 *      settings/  openThresholdCm, occupiedThresholdCm,
 *                 autoCloseDelaySec, occupiedHoldSec                 (app -> ESP32)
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
#include "garage_logic.h"   // pure decision logic (unit tested on PC)

// ----------------------------------------------------------------------------
// 1. PIN CONFIGURATION
// ----------------------------------------------------------------------------
//  HC-SR04  VCC  -> 5V (VIN)          HC-SR04 GND -> GND
//  HC-SR04  TRIG -> GPIO25
//  HC-SR04  ECHO -> 1k ohm -> GPIO26 , and GPIO26 -> 2k ohm -> GND
//                   (voltage divider: the sensor outputs 5V, ESP32 pins are 3.3V!)
//  Servo    signal-> GPIO18 , red -> 5V (VIN) , brown -> GND  (common ground!)
//  LED      GPIO27 -> 220 ohm -> LED anode ; LED cathode -> GND
static const uint8_t PIN_TRIG  = 25;
static const uint8_t PIN_ECHO  = 26;
static const uint8_t PIN_SERVO = 18;
static const uint8_t PIN_LED   = 27;

// ----------------------------------------------------------------------------
// 2. TUNABLE CONSTANTS (hardware related; thresholds live in Firebase instead)
// ----------------------------------------------------------------------------
static const int      SERVO_CLOSED_DEG      = 0;     // barrier down
static const int      SERVO_OPEN_DEG        = 90;    // barrier up
static const uint32_t SERVO_STEP_PERIOD_MS  = 15;    // 1 deg every 15 ms -> smooth, 1.4 s sweep
static const uint32_t SONAR_PERIOD_MS       = 100;   // 10 measurements / second
static const uint32_t SONAR_NO_ECHO_MS      = 10;    // echo never started -> wiring fault
static const uint32_t SONAR_TIMEOUT_MS      = 60;    // echo never ended -> nothing in range
static const uint8_t  SONAR_FAULT_LIMIT     = 10;    // consecutive faults before sensorOk=false
static const float    SONAR_MAX_CM          = 400.0f;

static const uint32_t WIFI_RETRY_MS         = 10000; // time between reconnect attempts
static const uint32_t CMD_POLL_MS           = 1000;  // commands read period  (reaction < ~2 s)
static const uint32_t SETTINGS_POLL_MS      = 4000;  // settings read period
static const uint32_t PUSH_MIN_MS           = 500;   // min gap between pushes when data changed
static const uint32_t PUSH_HEARTBEAT_MS     = 2000;  // push at least this often (lastSeen)

static const char*    FW_VERSION            = "garage-1.0.0";
static const char*    BASE_PATH             = "/devices/garage_module";

// ----------------------------------------------------------------------------
// 3. SHARED STATE between loop() and cloudTask()
// ----------------------------------------------------------------------------
struct Telemetry {            // loop() -> cloud
  float distanceCm = -1.0f;
  bool  sensorOk   = true;
  bool  carDetected = false;
  bool  occupied   = false;
  bool  gateOpen   = false;
  bool  manualMode = false;
};
struct CloudInputs {          // cloud -> loop()
  bool           manualMode = false;   // commands/mode == "manual"
  bool           gateOpen   = false;   // commands/gateOpen
  GarageSettings settings;             // settings/*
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
// 4. ULTRASONIC SENSOR  (interrupt based -> no pulseIn(), no blocking)
// ----------------------------------------------------------------------------
static volatile uint32_t gEchoRiseUs = 0;
static volatile uint32_t gEchoWidthUs = 0;
static volatile bool     gEchoStarted = false;
static volatile bool     gEchoDone    = false;

void IRAM_ATTR onEchoEdge() {
  if (digitalRead(PIN_ECHO)) {
    gEchoRiseUs  = micros();
    gEchoStarted = true;
  } else if (gEchoStarted) {
    gEchoWidthUs = micros() - gEchoRiseUs;
    gEchoDone    = true;
  }
}

class Ultrasonic {
 public:
  void begin() {
    pinMode(PIN_TRIG, OUTPUT);
    digitalWrite(PIN_TRIG, LOW);
    pinMode(PIN_ECHO, INPUT_PULLDOWN);
    attachInterrupt(digitalPinToInterrupt(PIN_ECHO), onEchoEdge, CHANGE);
  }

  /** Call every loop(). Returns immediately. */
  void update(uint32_t now) {
    if (_waiting) {
      if (gEchoDone) {
        const float cm = (gEchoWidthUs * 0.0343f) / 2.0f;
        // A real HC-SR04 holds ECHO ~38 ms when nothing is in range -> "far away".
        pushSample(cm > SONAR_MAX_CM ? SONAR_MAX_CM : cm);
        _faults = 0;
        _waiting = false;
      } else if (!gEchoStarted && now - _trigMs > SONAR_NO_ECHO_MS) {
        registerFault(now);                    // sensor never answered
      } else if (gEchoStarted && now - _trigMs > SONAR_TIMEOUT_MS) {
        pushSample(SONAR_MAX_CM);              // echo too long -> out of range
        _faults = 0;
        _waiting = false;
      }
    }
    if (!_waiting && now - _trigMs >= SONAR_PERIOD_MS) {
      gEchoStarted = false;
      gEchoDone = false;
      digitalWrite(PIN_TRIG, HIGH);
      delayMicroseconds(10);                   // 10 us trigger pulse (datasheet minimum)
      digitalWrite(PIN_TRIG, LOW);
      _trigMs = now;
      _waiting = true;
    }
  }

  bool  ok() const { return _faults < SONAR_FAULT_LIMIT; }
  float distanceCm() const { return _median; }

 private:
  void registerFault(uint32_t now) {
    if (_faults < 255) _faults++;
    _waiting = false;
    _trigMs = now;   // next attempt after SONAR_PERIOD_MS
  }
  void pushSample(float cm) {
    _buf[_idx] = cm;
    _idx = (_idx + 1) % 3;
    if (_count < 3) _count++;
    float a = _buf[0], b = (_count > 1) ? _buf[1] : a, c = (_count > 2) ? _buf[2] : b;
    // median of three rejects single-sample spikes
    _median = (a > b) ? ((b > c) ? b : ((a > c) ? c : a)) : ((a > c) ? a : ((b > c) ? c : b));
  }

  float    _buf[3] = {0, 0, 0};
  float    _median = SONAR_MAX_CM;
  uint8_t  _idx = 0, _count = 0, _faults = 0;
  bool     _waiting = false;
  uint32_t _trigMs = 0;
};

// ----------------------------------------------------------------------------
// 5. SMOOTH, NON-BLOCKING SERVO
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
  int  target() const { return _target; }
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
static Ultrasonic       sonar;
static SmoothServo      barrier;
static GarageController controller;

static FirebaseData   fbdo;
static FirebaseAuth   fbAuth;
static FirebaseConfig fbConfig;

// ----------------------------------------------------------------------------
// 7. LED INDICATOR (non-blocking patterns)
// ----------------------------------------------------------------------------
static void updateLed(uint32_t now, const Telemetry& t) {
  bool on = false;
  switch (garageLedPattern(t.sensorOk, t.occupied, t.gateOpen)) {
    case GarageLed::SOLID:      on = true; break;
    case GarageLed::SLOW_BLINK: on = (now / 500) % 2 == 0; break;
    case GarageLed::FAST_BLINK: on = (now / 100) % 2 == 0; break;
    default:                    on = false; break;
  }
  digitalWrite(PIN_LED, on ? HIGH : LOW);
}

// ----------------------------------------------------------------------------
// 8. CLOUD TASK  (WiFi + Firebase) -- runs on core 0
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

  if (json.get(d, "gateOpen") && d.success) in.gateOpen = d.boolValue;
  else { seed.set("gateOpen", false); needSeed = true; }

  writeInputs(in);
  if (needSeed) {
    Firebase.RTDB.updateNode(&fbdo, path.c_str(), &seed);
    Serial.println("[FB] seeded default commands");
  }
}

/** Reads settings/ (automation thresholds). Missing keys are created with defaults. */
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
  GarageSettings def;  // defaults

  if (json.get(d, "openThresholdCm") && d.success) in.settings.openThresholdCm = d.floatValue;
  else { seed.set("openThresholdCm", (double)def.openThresholdCm); needSeed = true; }

  if (json.get(d, "occupiedThresholdCm") && d.success) in.settings.occupiedThresholdCm = d.floatValue;
  else { seed.set("occupiedThresholdCm", (double)def.occupiedThresholdCm); needSeed = true; }

  if (json.get(d, "autoCloseDelaySec") && d.success) in.settings.autoCloseDelaySec = (uint16_t)d.intValue;
  else { seed.set("autoCloseDelaySec", (int)def.autoCloseDelaySec); needSeed = true; }

  if (json.get(d, "occupiedHoldSec") && d.success) in.settings.occupiedHoldSec = (uint16_t)d.intValue;
  else { seed.set("occupiedHoldSec", (int)def.occupiedHoldSec); needSeed = true; }

  // Sanity: occupied threshold must be below the open threshold.
  if (in.settings.occupiedThresholdCm >= in.settings.openThresholdCm) {
    in.settings.occupiedThresholdCm = in.settings.openThresholdCm * 0.5f;
    Serial.println("[CFG] occupiedThreshold >= openThreshold, using half of openThreshold");
  }
  writeInputs(in);
  if (needSeed) {
    Firebase.RTDB.updateNode(&fbdo, path.c_str(), &seed);
    Serial.println("[FB] seeded default settings");
  }
  Serial.printf("[CFG] open=%.0fcm occupied=%.0fcm autoClose=%us hold=%us\n",
                in.settings.openThresholdCm, in.settings.occupiedThresholdCm,
                in.settings.autoCloseDelaySec, in.settings.occupiedHoldSec);
}

/** Publishes sensors + status + alert in ONE request. */
static bool pushTelemetry(const Telemetry& t) {
  FirebaseJson json;
  json.set("sensors/distanceCm", (double)((int)(t.distanceCm * 10.0f + 0.5f) / 10.0f));
  json.set("sensors/carDetected", t.carDetected);
  json.set("sensors/occupied", t.occupied);
  json.set("sensors/sensorOk", t.sensorOk);

  json.set("status/gateState", t.gateOpen ? "OPEN" : "CLOSED");
  json.set("status/mode", t.manualMode ? "manual" : "auto");
  json.set("status/lastSeen/.sv", "timestamp");           // server time (ms), no NTP needed
  json.set("status/ip", WiFi.localIP().toString());
  json.set("status/rssi", WiFi.RSSI());
  json.set("status/uptimeSec", (int)(millis() / 1000));
  json.set("status/wifiReconnects", (int)gWifiReconnects);
  json.set("status/fw", FW_VERSION);

  json.set("alerts/active", !t.sensorOk);
  json.set("alerts/message", t.sensorOk ? "" : "Ultrasonic sensor not responding - check wiring");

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
    const bool changed = !havePushed || t.gateOpen != lastPushed.gateOpen ||
                         t.occupied != lastPushed.occupied || t.carDetected != lastPushed.carDetected ||
                         t.sensorOk != lastPushed.sensorOk || t.manualMode != lastPushed.manualMode;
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
// 9. ARDUINO ENTRY POINTS
// ----------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(300);  // setup() only: lets the serial monitor attach
  Serial.printf("\n=== Smart Garage %s ===\n", FW_VERSION);

  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW);
  sonar.begin();
  barrier.begin(PIN_SERVO, SERVO_CLOSED_DEG);   // start with the barrier down

  WiFi.mode(WIFI_STA);
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("[WiFi] connecting to \"%s\" ...\n", WIFI_SSID);

  xTaskCreatePinnedToCore(cloudTask, "cloud", 16384, nullptr, 1, nullptr, 0);
}

void loop() {
  const uint32_t now = millis();

  sonar.update(now);

  // Use the latest cloud-provided commands/settings (defaults until first sync).
  const CloudInputs in = readInputs();
  controller.update(now, sonar.ok(), sonar.distanceCm(), in.manualMode, in.gateOpen, in.settings);

  barrier.setTarget(controller.gateOpen() ? SERVO_OPEN_DEG : SERVO_CLOSED_DEG);
  barrier.update(now);

  Telemetry t;
  t.distanceCm  = sonar.distanceCm();
  t.sensorOk    = sonar.ok();
  t.carDetected = controller.carDetected();
  t.occupied    = controller.occupied();
  t.gateOpen    = controller.gateOpen();
  t.manualMode  = in.manualMode;
  writeTelemetry(t);
  updateLed(now, t);

  // Serial debug: once per second, plus immediately on every state change.
  static uint32_t lastLog = 0;
  static bool prevGate = false, prevOcc = false, prevOk = true;
  if (now - lastLog >= 1000 || prevGate != t.gateOpen || prevOcc != t.occupied || prevOk != t.sensorOk) {
    lastLog = now;
    prevGate = t.gateOpen; prevOcc = t.occupied; prevOk = t.sensorOk;
    Serial.printf("[GARAGE] d=%.1fcm car=%d occupied=%d gate=%s mode=%s sensor=%s wifi=%s\n",
                  t.distanceCm, t.carDetected, t.occupied, t.gateOpen ? "OPEN" : "CLOSED",
                  t.manualMode ? "manual" : "auto", t.sensorOk ? "ok" : "FAULT",
                  WiFi.status() == WL_CONNECTED ? "up" : "DOWN");
  }
}
