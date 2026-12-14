/*
 * ============================================================================
 *  GARAGE MODULE  --  smart garage gate
 *  Student: <STUDENT NAME>
 * ============================================================================
 *  Sensor   : HC-SR04 ultrasonic  TRIG -> GPIO 16, ECHO -> GPIO 17
 *             (ECHO is 5 V: use a voltage divider, e.g. 1k + 2k, to 3.3 V)
 *  Actuator : Gate servo           -> GPIO 27
 *
 *  Automation (mode "auto"):
 *    car closer than openThresholdCm  -> gate OPENS
 *    gate open for autoCloseDelaySec and no car for 3 samples -> gate CLOSES
 *    car closer than occupiedThresholdCm for occupiedHoldSec   -> occupied = true
 *  Manual (mode "manual"): gate follows commands/gateOpen.
 *
 *  Firebase: /devices/garage_module
 *    sensors/  distanceCm, carDetected, occupied, sensorOk
 *    status/   gateState ("OPEN"/"CLOSED"), mode, lastSeen
 *    alerts/   active, message            (sensor not responding)
 *    commands/ mode ("auto"/"manual"), gateOpen (bool)
 *    settings/ openThresholdCm (15), occupiedThresholdCm (8),
 *              autoCloseDelaySec (3), occupiedHoldSec (3)
 * ============================================================================
 */
#ifndef GARAGE_MODULE_H
#define GARAGE_MODULE_H

#include <Arduino.h>
#include <ESP32Servo.h>

// ---- Pins ----
#define GARAGE_TRIG_PIN 16
#define GARAGE_ECHO_PIN 17
#define GARAGE_SERVO_PIN 27

#define GARAGE_CLOSED_ANGLE 0
#define GARAGE_OPEN_ANGLE 90

// Defaults, used until the app saves settings.
#define GARAGE_DEFAULT_OPEN_CM 15.0
#define GARAGE_DEFAULT_OCCUPIED_CM 8.0
#define GARAGE_DEFAULT_CLOSE_DELAY_SEC 3
#define GARAGE_DEFAULT_OCCUPIED_HOLD_SEC 3

#define GARAGE_SAMPLE_INTERVAL_MS 150
#define GARAGE_DEBOUNCE_SAMPLES 3
#define GARAGE_MAX_MISSES 20           // ~3 s without any echo = sensor problem
#define GARAGE_DISTANCE_CHANGE_TO_SEND 2.0

Servo garageServo;

// ---- Settings and commands (from Firebase) ----
float garageOpenCm = GARAGE_DEFAULT_OPEN_CM;
float garageOccupiedCm = GARAGE_DEFAULT_OCCUPIED_CM;
int garageCloseDelaySec = GARAGE_DEFAULT_CLOSE_DELAY_SEC;
int garageOccupiedHoldSec = GARAGE_DEFAULT_OCCUPIED_HOLD_SEC;
bool garageManualMode = false;
bool garageCmdGateOpen = false;

// ---- Current state ----
float garageDistanceCm = -1;  // -1 = no echo
bool garageCarDetected = false;
bool garageOccupied = false;
bool garageSensorOk = true;
bool isGarageOpen = false;
int garageMissCount = 0;
int garageCloseStreak = 0;
unsigned long garageOpenedAtMs = 0;
unsigned long garageNearSinceMs = 0;

// ---- Firebase timing ----
bool garageChanged = true;
float garageLastSentDistance = -1;
unsigned long garageLastSampleMs = 0;
unsigned long garageLastReadMs = 0;
unsigned long garageLastSendMs = 0;

// Returns the distance in cm, or -1 if no echo came back.
// pulseIn waits at most 25 ms (sensor limit), so this is not a long block.
float readGarageDistanceCm() {
  digitalWrite(GARAGE_TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(GARAGE_TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(GARAGE_TRIG_PIN, LOW);

  long durationUs = pulseIn(GARAGE_ECHO_PIN, HIGH, 25000);
  if (durationUs <= 0) return -1.0;
  return (durationUs * 0.0343f) / 2.0f;
}

void setGarageOpen(bool openState) {
  if (openState == isGarageOpen) return;
  isGarageOpen = openState;
  garageServo.write(openState ? GARAGE_OPEN_ANGLE : GARAGE_CLOSED_ANGLE);
  if (openState) {
    garageOpenedAtMs = millis();
    garageCloseStreak = 0;
  }
  garageChanged = true;
  Serial.printf("[GARAGE] Gate -> %s\n", openState ? "OPEN" : "CLOSED");
}

// Reads the ultrasonic sensor and updates carDetected / occupied / sensorOk.
void readGarageSensor() {
  unsigned long now = millis();
  float distance = readGarageDistanceCm();

  if (distance < 0) {
    // No echo: nothing in range, or the sensor is disconnected.
    garageDistanceCm = -1;
    if (++garageMissCount >= GARAGE_MAX_MISSES && garageSensorOk) {
      garageSensorOk = false;
      garageChanged = true;
      Serial.println("[GARAGE] Sensor not responding - check wiring");
    }
  } else {
    garageDistanceCm = distance;
    garageMissCount = 0;
    if (!garageSensorOk) {
      garageSensorOk = true;
      garageChanged = true;
      Serial.println("[GARAGE] Sensor OK again");
    }
  }

  bool carNear = garageDistanceCm > 0.5f && garageDistanceCm <= garageOpenCm;
  if (carNear != garageCarDetected) {
    garageCarDetected = carNear;
    garageChanged = true;
  }

  // Occupied = car very close for occupiedHoldSec seconds.
  bool veryClose = garageDistanceCm > 0.5f && garageDistanceCm <= garageOccupiedCm;
  if (!veryClose) garageNearSinceMs = 0;
  else if (garageNearSinceMs == 0) garageNearSinceMs = now;
  bool occupied = veryClose && (now - garageNearSinceMs >= (unsigned long)garageOccupiedHoldSec * 1000UL);
  if (occupied != garageOccupied) {
    garageOccupied = occupied;
    garageChanged = true;
  }

  if (garageDistanceCm > 0 &&
      fabs(garageDistanceCm - garageLastSentDistance) >= GARAGE_DISTANCE_CHANGE_TO_SEND) {
    garageChanged = true;
  }

  // Automatic gate (same logic as before, thresholds now from Firebase).
  if (!garageManualMode) {
    if (!isGarageOpen) {
      if (garageCarDetected) setGarageOpen(true);
    } else if (now - garageOpenedAtMs >= (unsigned long)garageCloseDelaySec * 1000UL) {
      if (!garageCarDetected) {
        if (++garageCloseStreak >= GARAGE_DEBOUNCE_SAMPLES) setGarageOpen(false);
      } else {
        garageCloseStreak = 0;
      }
    }
  }
}

// Reads commands and settings from Firebase.
void readGarageFromFirebase() {
  if (!readModuleData("garage_module")) return;
  FirebaseJson &json = fbdo.jsonObject();

  bool manual = jsonString(json, "commands/mode", "auto") == "manual";
  garageCmdGateOpen = jsonBool(json, "commands/gateOpen", garageCmdGateOpen);

  float openCm = jsonFloat(json, "settings/openThresholdCm", GARAGE_DEFAULT_OPEN_CM);
  float occupiedCm = jsonFloat(json, "settings/occupiedThresholdCm", GARAGE_DEFAULT_OCCUPIED_CM);
  int closeDelay = jsonInt(json, "settings/autoCloseDelaySec", GARAGE_DEFAULT_CLOSE_DELAY_SEC);
  int holdSec = jsonInt(json, "settings/occupiedHoldSec", GARAGE_DEFAULT_OCCUPIED_HOLD_SEC);

  if (manual != garageManualMode) {
    garageManualMode = manual;
    garageChanged = true;
    Serial.printf("[GARAGE] Mode -> %s\n", manual ? "manual" : "auto");
  }
  if (openCm != garageOpenCm || occupiedCm != garageOccupiedCm ||
      closeDelay != garageCloseDelaySec || holdSec != garageOccupiedHoldSec) {
    garageOpenCm = openCm;
    garageOccupiedCm = occupiedCm;
    garageCloseDelaySec = closeDelay;
    garageOccupiedHoldSec = holdSec;
    Serial.printf("[GARAGE] New settings: open<=%.0fcm occupied<=%.0fcm close after %ds hold %ds\n",
                  openCm, occupiedCm, closeDelay, holdSec);
  }
}

// Sends readings + gate state to Firebase (one request).
void sendGarageToFirebase() {
  FirebaseJson json;
  if (garageDistanceCm > 0) json.set("sensors/distanceCm", garageDistanceCm);  // left out when no echo
  json.set("sensors/carDetected", garageCarDetected);
  json.set("sensors/occupied", garageOccupied);
  json.set("sensors/sensorOk", garageSensorOk);
  json.set("status/gateState", isGarageOpen ? "OPEN" : "CLOSED");
  json.set("status/mode", garageManualMode ? "manual" : "auto");
  json.set("alerts/active", !garageSensorOk);
  json.set("alerts/message", garageSensorOk ? "" : "Garage sensor not responding - check wiring");

  garageLastSendMs = millis();
  if (sendModuleData("garage_module", json)) {
    garageChanged = false;
    garageLastSentDistance = garageDistanceCm;
    Serial.printf("[GARAGE] sent: d=%.1fcm car=%d occupied=%d gate=%s mode=%s sensor=%s\n",
                  garageDistanceCm, garageCarDetected, garageOccupied,
                  isGarageOpen ? "OPEN" : "CLOSED", garageManualMode ? "manual" : "auto",
                  garageSensorOk ? "ok" : "FAULT");
  }
}

void setupGarageModule() {
  pinMode(GARAGE_TRIG_PIN, OUTPUT);
  pinMode(GARAGE_ECHO_PIN, INPUT);
  digitalWrite(GARAGE_TRIG_PIN, LOW);

  garageServo.attach(GARAGE_SERVO_PIN);
  garageServo.write(GARAGE_CLOSED_ANGLE);
  Serial.println("[GARAGE] Module started (TRIG=16, ECHO=17, gate servo=27)");
}

void runGarageModule() {
  unsigned long now = millis();

  // 1. Read the sensor (+ automatic gate in auto mode)
  if (now - garageLastSampleMs >= GARAGE_SAMPLE_INTERVAL_MS) {
    garageLastSampleMs = now;
    readGarageSensor();
  }

  // 2. Manual mode: the gate follows the app
  if (garageManualMode) setGarageOpen(garageCmdGateOpen);

  // 3. Firebase
  if (!cloudReady()) return;
  if (now - garageLastReadMs >= READ_INTERVAL_MS) {
    garageLastReadMs = now;
    readGarageFromFirebase();
  }
  if (timeToSend(garageChanged, garageLastSendMs)) {
    sendGarageToFirebase();
  }
}

#endif
