/*
 * ============================================================================
 *  RAIN MODULE  --  rain sensor + automatic window
 *  Student: <STUDENT NAME>
 * ============================================================================
 *  Sensor   : Raindrop sensor AO -> GPIO 35 (ADC1, works while WiFi is on)
 *  Actuator : Window servo       -> GPIO 32
 *
 *  Raw reading: 4095 = dry, lower = wetter.  rainPercent = wetness 0-100 %.
 *  Default threshold 46 % wetness = raw ~2200 (the value tested on the hardware).
 *
 *  Automation (mode "auto"):
 *    wetness >= rainThresholdPercent (3 samples in a row) -> isRaining,
 *      window CLOSES, alert
 *    wetness below the threshold (3 samples in a row) -> dry; after
 *      reopenDelaySec and if autoReopen -> window RE-OPENS (only if rain closed it)
 *  Manual (mode "manual"): window follows commands/roofClosed.
 *
 *  Firebase: /devices/rain_module
 *    sensors/  rainRaw, rainPercent, isRaining, sensorOk
 *    status/   windowState ("OPEN"/"CLOSED"), closedByRain, mode, lastSeen
 *    alerts/   active, message            (rain detected / sensor problem)
 *    commands/ mode ("auto"/"manual"), roofClosed (bool)
 *    settings/ rainThresholdPercent (46), autoReopen (true), reopenDelaySec (5)
 * ============================================================================
 */
#ifndef RAIN_MODULE_H
#define RAIN_MODULE_H

#include <Arduino.h>
#include <ESP32Servo.h>

// ---- Pins ----
const int RAIN_PIN       = 35;
const int RAIN_SERVO_PIN = 32;

// Window positions
const int RAIN_OPEN_ANGLE   = 0;
const int RAIN_CLOSED_ANGLE = 90;

// Calibration (hardware, not a setting)
const int RAIN_FAULT_RAW = 50;    // ~0 means the sensor has no power / is unplugged

// Defaults, used until the app saves settings.
// 46 % wetness = raw ~2200, the threshold tested on the real sensor.
const int  RAIN_DEFAULT_THRESHOLD_PERCENT = 46;
const bool RAIN_DEFAULT_AUTO_REOPEN       = true;
const int  RAIN_DEFAULT_REOPEN_DELAY_SEC  = 5;

const unsigned long RAIN_SAMPLE_INTERVAL_MS = 400;
const int RAIN_DEBOUNCE_SAMPLES = 3;
const int RAIN_PERCENT_CHANGE_TO_SEND = 3;

Servo windowServo;

// ---- Settings and commands (from Firebase) ----
int  rainThresholdPercent = RAIN_DEFAULT_THRESHOLD_PERCENT;
bool rainAutoReopen       = RAIN_DEFAULT_AUTO_REOPEN;
int  rainReopenDelaySec   = RAIN_DEFAULT_REOPEN_DELAY_SEC;
bool rainManualMode = false;
bool rainCmdWindowClosed = false;

// ---- Current state ----
int  rainRaw = 4095;
int  rainPercent = 0;
bool isRaining = false;
bool rainSensorOk = true;
bool windowClosed = false;
bool closedByRain = false;
unsigned long rainLastWetMs = 0;
int rainMatchCount = 0;

// ---- Firebase timing ----
bool rainChanged = true;
int  rainLastSentPercent = 0;
unsigned long rainLastSampleMs = 0;
unsigned long rainLastReadMs = 0;
unsigned long rainLastSendMs = 0;

// Average of 10 readings to smooth out noise.
int readRain() {
  long sum = 0;
  for (int i = 0; i < 10; i++) {
    sum += analogRead(RAIN_PIN);
  }
  return sum / 10;
}

void setWindowClosed(bool closed, bool becauseOfRain) {
  if (closed == windowClosed) return;
  windowClosed = closed;
  closedByRain = closed && becauseOfRain;
  windowServo.write(closed ? RAIN_CLOSED_ANGLE : RAIN_OPEN_ANGLE);
  rainChanged = true;
  Serial.printf("[RAIN] Window -> %s%s\n", closed ? "CLOSED" : "OPEN", closedByRain ? " (rain)" : "");
}

// Reads the sensor and updates isRaining / sensorOk.
void readRainSensor() {
  unsigned long now = millis();
  rainRaw = readRain();
  rainPercent = (4095 - rainRaw) * 100 / 4095;

  bool ok = rainRaw > RAIN_FAULT_RAW;
  if (ok != rainSensorOk) {
    rainSensorOk = ok;
    rainChanged = true;
    Serial.println(ok ? "[RAIN] Sensor OK again" : "[RAIN] Sensor not responding - check wiring");
  }
  if (!rainSensorOk) return;  // keep the last state while the sensor is faulty

  // Wet or dry right now? Only switch after 3 samples in a row agree.
  bool wetNow = rainPercent >= rainThresholdPercent;
  if (wetNow) rainLastWetMs = now;
  if (wetNow == isRaining) {
    rainMatchCount = 0;
  } else if (++rainMatchCount >= RAIN_DEBOUNCE_SAMPLES) {
    isRaining = wetNow;
    rainMatchCount = 0;
    rainChanged = true;
    Serial.printf("[RAIN] %s | AO=%d (wetness %d%%)\n", isRaining ? "WET" : "DRY", rainRaw, rainPercent);
  }

  if (abs(rainPercent - rainLastSentPercent) >= RAIN_PERCENT_CHANGE_TO_SEND) rainChanged = true;
}

// Reads commands and settings from Firebase.
void readRainFromFirebase() {
  if (!readModuleData("rain_module")) return;
  FirebaseJson &json = fbdo.jsonObject();

  bool manual = jsonString(json, "commands/mode", "auto") == "manual";
  rainCmdWindowClosed = jsonBool(json, "commands/roofClosed", rainCmdWindowClosed);

  int threshold = jsonInt(json, "settings/rainThresholdPercent", RAIN_DEFAULT_THRESHOLD_PERCENT);
  bool autoReopen = jsonBool(json, "settings/autoReopen", RAIN_DEFAULT_AUTO_REOPEN);
  int reopenDelay = jsonInt(json, "settings/reopenDelaySec", RAIN_DEFAULT_REOPEN_DELAY_SEC);

  if (manual != rainManualMode) {
    rainManualMode = manual;
    rainChanged = true;
    Serial.printf("[RAIN] Mode -> %s\n", manual ? "manual" : "auto");
  }
  if (threshold != rainThresholdPercent || autoReopen != rainAutoReopen || reopenDelay != rainReopenDelaySec) {
    rainThresholdPercent = threshold;
    rainAutoReopen = autoReopen;
    rainReopenDelaySec = reopenDelay;
    Serial.printf("[RAIN] New settings: threshold=%d%% autoReopen=%d reopenDelay=%ds\n",
                  threshold, autoReopen, reopenDelay);
  }
}

// Sends readings + window state to Firebase (one request).
void sendRainToFirebase() {
  String alertMessage = "";
  if (!rainSensorOk) alertMessage = "Rain sensor not responding - check wiring";
  else if (isRaining) alertMessage = windowClosed ? "Rain detected - window closed" : "Rain detected!";

  FirebaseJson json;
  json.set("sensors/rainRaw", rainRaw);
  json.set("sensors/rainPercent", rainPercent);
  json.set("sensors/isRaining", isRaining);
  json.set("sensors/sensorOk", rainSensorOk);
  json.set("status/windowState", windowClosed ? "CLOSED" : "OPEN");
  json.set("status/closedByRain", closedByRain);
  json.set("status/mode", rainManualMode ? "manual" : "auto");
  json.set("alerts/active", alertMessage.length() > 0);
  json.set("alerts/message", alertMessage);

  rainLastSendMs = millis();
  if (sendModuleData("rain_module", json)) {
    rainChanged = false;
    rainLastSentPercent = rainPercent;
    Serial.printf("[RAIN] sent: raw=%d wet=%d%% raining=%d window=%s mode=%s sensor=%s\n",
                  rainRaw, rainPercent, isRaining, windowClosed ? "CLOSED" : "OPEN",
                  rainManualMode ? "manual" : "auto", rainSensorOk ? "ok" : "FAULT");
  }
}

void setupRainModule() {
  analogReadResolution(12);
  analogSetPinAttenuation(RAIN_PIN, ADC_11db);

  windowServo.attach(RAIN_SERVO_PIN);
  windowServo.write(RAIN_OPEN_ANGLE);
  Serial.println("[RAIN] Module started (rain AO=35, window servo=32)");
}

void runRainModule() {
  unsigned long now = millis();

  // 1. Read the sensor
  if (now - rainLastSampleMs >= RAIN_SAMPLE_INTERVAL_MS) {
    rainLastSampleMs = now;
    readRainSensor();
  }

  // 2. Automation or manual commands
  if (rainManualMode) {
    setWindowClosed(rainCmdWindowClosed, false);
  } else if (isRaining) {
    setWindowClosed(true, true);
  } else if (windowClosed && closedByRain && rainAutoReopen &&
             now - rainLastWetMs >= (unsigned long)rainReopenDelaySec * 1000UL) {
    setWindowClosed(false, false);
  }

  // 3. Firebase
  if (!cloudReady()) return;
  if (now - rainLastReadMs >= READ_INTERVAL_MS) {
    rainLastReadMs = now;
    readRainFromFirebase();
  }
  if (timeToSend(rainChanged, rainLastSendMs)) {
    sendRainToFirebase();
  }
}

#endif
