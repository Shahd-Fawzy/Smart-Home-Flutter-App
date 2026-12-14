/*
 * ============================================================================
 *  ROOM MODULE  --  smart lighting + curtain
 *  Student: <STUDENT NAME>
 * ============================================================================
 *  Sensor   : LDR light sensor (analog)   -> GPIO 34
 *  Actuators: LED                         -> GPIO 26
 *             Curtain servo               -> GPIO 25
 *
 *  Automation (mode "auto"):
 *    dark  -> LED ON,  curtain CLOSED
 *    bright-> LED OFF, curtain OPEN
 *  Manual (mode "manual"): LED and curtain follow the app commands.
 *
 *  Firebase: /devices/room_module
 *    sensors/  lightLevel (0-4095), isDark
 *    status/   led, curtainState ("OPEN"/"CLOSED"), mode, lastSeen
 *    commands/ mode ("auto"/"manual"), led (bool), curtainOpen (bool)
 *    settings/ darkThreshold (default 2000)
 * ============================================================================
 */
#ifndef ROOM_MODULE_H
#define ROOM_MODULE_H

#include <Arduino.h>
#include <ESP32Servo.h>

// ---- Pins ----
#define ROOM_LDR_PIN 34
#define ROOM_LED_PIN 26
#define CURTAIN_SERVO_PIN 25

#define CURTAIN_OPEN_ANGLE 0
#define CURTAIN_CLOSED_ANGLE 90

// Default threshold, used until the app saves settings/darkThreshold.
// Depending on the LDR wiring, dark may read higher or lower than bright.
#define ROOM_DEFAULT_DARK_THRESHOLD 2000
#define ROOM_DARK_IS_GREATER true
#define ROOM_SAMPLE_INTERVAL_MS 400
#define ROOM_DEBOUNCE_SAMPLES 3
#define ROOM_LIGHT_CHANGE_TO_SEND 100  // send when the light level moves this much

Servo curtainServo;

// ---- Settings and commands (from Firebase) ----
int roomDarkThreshold = ROOM_DEFAULT_DARK_THRESHOLD;
bool roomManualMode = false;
bool roomCmdLed = false;
bool roomCmdCurtainOpen = true;

// ---- Current state ----
int roomLightLevel = 0;
bool roomIsDark = false;
bool roomLedOn = false;
bool roomCurtainOpen = true;
int roomDebounceCount = 0;

// ---- Firebase timing ----
bool roomChanged = true;
int roomLastSentLight = 0;
unsigned long roomLastSampleMs = 0;
unsigned long roomLastReadMs = 0;
unsigned long roomLastSendMs = 0;

// Turns the LED and curtain on/off. Does nothing if they are already there.
void setRoomOutputs(bool ledOn, bool curtainOpen) {
  if (ledOn == roomLedOn && curtainOpen == roomCurtainOpen) return;
  roomLedOn = ledOn;
  roomCurtainOpen = curtainOpen;
  digitalWrite(ROOM_LED_PIN, ledOn ? HIGH : LOW);
  curtainServo.write(curtainOpen ? CURTAIN_OPEN_ANGLE : CURTAIN_CLOSED_ANGLE);
  roomChanged = true;
  Serial.printf("[ROOM] LED %s | curtain %s\n", ledOn ? "ON" : "OFF", curtainOpen ? "OPEN" : "CLOSED");
}

// Reads the LDR. isDark only changes after 3 samples in a row agree (debounce).
void readRoomSensor() {
  roomLightLevel = analogRead(ROOM_LDR_PIN);
  bool darkNow = ROOM_DARK_IS_GREATER ? (roomLightLevel > roomDarkThreshold)
                                      : (roomLightLevel < roomDarkThreshold);
  if (darkNow == roomIsDark) {
    roomDebounceCount = 0;
  } else if (++roomDebounceCount >= ROOM_DEBOUNCE_SAMPLES) {
    roomIsDark = darkNow;
    roomDebounceCount = 0;
    roomChanged = true;
    Serial.printf("[ROOM] Light %d -> %s\n", roomLightLevel, roomIsDark ? "DARK" : "BRIGHT");
  }
  if (abs(roomLightLevel - roomLastSentLight) >= ROOM_LIGHT_CHANGE_TO_SEND) roomChanged = true;
}

// Reads commands and settings from Firebase.
void readRoomFromFirebase() {
  if (!readModuleData("room_module")) return;
  FirebaseJson &json = fbdo.jsonObject();

  bool manual = jsonString(json, "commands/mode", "auto") == "manual";
  roomCmdLed = jsonBool(json, "commands/led", roomCmdLed);
  roomCmdCurtainOpen = jsonBool(json, "commands/curtainOpen", roomCmdCurtainOpen);
  int threshold = jsonInt(json, "settings/darkThreshold", ROOM_DEFAULT_DARK_THRESHOLD);

  if (manual != roomManualMode) {
    roomManualMode = manual;
    roomChanged = true;
    Serial.printf("[ROOM] Mode -> %s\n", manual ? "manual" : "auto");
  }
  if (threshold != roomDarkThreshold) {
    roomDarkThreshold = threshold;
    Serial.printf("[ROOM] New dark threshold: %d\n", threshold);
  }
}

// Sends readings + actuator state to Firebase (one request).
void sendRoomToFirebase() {
  FirebaseJson json;
  json.set("sensors/lightLevel", roomLightLevel);
  json.set("sensors/isDark", roomIsDark);
  json.set("status/led", roomLedOn);
  json.set("status/curtainState", roomCurtainOpen ? "OPEN" : "CLOSED");
  json.set("status/mode", roomManualMode ? "manual" : "auto");

  roomLastSendMs = millis();  // also on failure, so we don't retry every loop
  if (sendModuleData("room_module", json)) {
    roomChanged = false;
    roomLastSentLight = roomLightLevel;
    Serial.printf("[ROOM] sent: light=%d dark=%d led=%d curtain=%s mode=%s\n",
                  roomLightLevel, roomIsDark, roomLedOn,
                  roomCurtainOpen ? "OPEN" : "CLOSED", roomManualMode ? "manual" : "auto");
  }
}

void setupRoomModule() {
  analogReadResolution(12);
  pinMode(ROOM_LED_PIN, OUTPUT);
  digitalWrite(ROOM_LED_PIN, LOW);

  curtainServo.attach(CURTAIN_SERVO_PIN);
  curtainServo.write(CURTAIN_OPEN_ANGLE);
  Serial.println("[ROOM] Module started (LDR=34, LED=26, curtain servo=25)");
}

void runRoomModule() {
  unsigned long now = millis();

  // 1. Read the sensor
  if (now - roomLastSampleMs >= ROOM_SAMPLE_INTERVAL_MS) {
    roomLastSampleMs = now;
    readRoomSensor();
  }

  // 2. Automation or manual commands
  if (roomManualMode) {
    setRoomOutputs(roomCmdLed, roomCmdCurtainOpen);
  } else {
    setRoomOutputs(roomIsDark, !roomIsDark);
  }

  // 3. Firebase (skipped while offline; the automation above keeps working)
  if (!cloudReady()) return;
  if (now - roomLastReadMs >= READ_INTERVAL_MS) {
    roomLastReadMs = now;
    readRoomFromFirebase();
  }
  if (timeToSend(roomChanged, roomLastSendMs)) {
    sendRoomToFirebase();
  }
}

#endif
