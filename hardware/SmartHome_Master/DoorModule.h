/*
 * ============================================================================
 *  DOOR MODULE  --  RFID smart door lock
 *  Student: <STUDENT NAME>
 * ============================================================================
 *  Sensor   : MFRC522 RFID reader  SDA(SS)=5, SCK=18, MOSI=23, MISO=19, RST=21
 *             (3.3 V only!)
 *  Actuators: Door servo           -> GPIO 13
 *             Buzzer / LED         -> GPIO 14
 *
 *  Behaviour:
 *    authorised card  -> one short beep, door OPENS
 *    unknown card     -> two short beeps, door stays locked, alert in the app
 *    app button       -> commands/lock = "OPEN" or "LOCKED"
 *    autoLock = true  -> door locks again after autoLockSec seconds (default 3)
 *    RFID reader missing/unsoldered -> RFID is skipped and re-checked every 5 s,
 *                                      the rest of the system keeps working
 *  The door always follows commands/lock. When the ESP32 opens or locks the
 *  door by itself (card / auto-lock) it writes commands/lock too, so the app
 *  and the hardware never disagree.
 *
 *  Firebase: /devices/door_module
 *    sensors/  lastCardUid, lastAccess ("granted"/"denied"/"none")
 *    status/   lockState ("OPEN"/"LOCKED"), lastSeen
 *    alerts/   active, message            (unknown card, shown for 10 s)
 *    commands/ lock ("OPEN"/"LOCKED")
 *    settings/ autoLock (true), autoLockSec (3)
 * ============================================================================
 */
#ifndef DOOR_MODULE_H
#define DOOR_MODULE_H

#include <Arduino.h>
#include <SPI.h>
#include <MFRC522.h>
#include <ESP32Servo.h>

// ---- Pins ----
#define DOOR_RFID_SS_PIN   5
#define DOOR_RFID_SCK_PIN  18
#define DOOR_RFID_MOSI_PIN 23
#define DOOR_RFID_MISO_PIN 19
#define DOOR_RFID_RST_PIN  21
#define DOOR_SERVO_PIN     13
#define DOOR_BUZZER_PIN    14

#define DOOR_LOCKED_ANGLE 0
#define DOOR_OPEN_ANGLE   90

// PLACEHOLDER: scan your card once, copy the UID printed in the Serial
// Monitor (e.g. "A1 B2 C3 D4") and paste it here.
#define DOOR_AUTHORIZED_UID "DE AD BE EF"

// Defaults, used until the app saves settings.
#define DOOR_DEFAULT_AUTO_LOCK true
#define DOOR_DEFAULT_AUTO_LOCK_SEC 3

#define DOOR_RFID_INTERVAL_MS 100
#define DOOR_RFID_RETRY_MS 5000        // re-check a missing RFID reader every 5 s
#define DOOR_ALERT_SHOW_MS 10000

MFRC522 rfid(DOOR_RFID_SS_PIN, DOOR_RFID_RST_PIN);
Servo doorServo;

// ---- Settings (from Firebase) ----
bool doorAutoLock = DOOR_DEFAULT_AUTO_LOCK;
int doorAutoLockSec = DOOR_DEFAULT_AUTO_LOCK_SEC;

// ---- Current state ----
bool doorOpen = false;
bool rfidAvailable = false;
String doorLastCardUid = "";
String doorLastAccess = "none";
bool doorAlertActive = false;
unsigned long doorOpenedAtMs = 0;
unsigned long doorDeniedAtMs = 0;
unsigned long doorLastRfidRetryMs = 0;

// ---- Non-blocking buzzer ----
int beepsRemaining = 0;
unsigned long buzzerNextToggleMs = 0;
bool buzzerOn = false;
int beepOnMs = 120;
int beepGapMs = 100;

// ---- Firebase timing ----
bool doorChanged = true;
bool doorCommandNeedsSync = false;  // the ESP32 changed the door itself
unsigned long doorLastRfidMs = 0;
unsigned long doorLastReadMs = 0;
unsigned long doorLastSendMs = 0;

// Starts a beep pattern: `count` beeps of onMs, with gapMs between them.
void startBeep(int count, int onMs, int gapMs) {
  beepsRemaining = count;
  beepOnMs = onMs;
  beepGapMs = gapMs;
  buzzerOn = true;
  digitalWrite(DOOR_BUZZER_PIN, HIGH);
  buzzerNextToggleMs = millis() + onMs;
}

// Called every loop: switches the buzzer on/off without delay().
void updateBuzzer(unsigned long now) {
  if (beepsRemaining <= 0) {
    if (buzzerOn) {
      digitalWrite(DOOR_BUZZER_PIN, LOW);
      buzzerOn = false;
    }
    return;
  }
  if ((long)(now - buzzerNextToggleMs) >= 0) {
    if (buzzerOn) {
      digitalWrite(DOOR_BUZZER_PIN, LOW);
      buzzerOn = false;
      beepsRemaining--;
      buzzerNextToggleMs = now + beepGapMs;
    } else {
      digitalWrite(DOOR_BUZZER_PIN, HIGH);
      buzzerOn = true;
      buzzerNextToggleMs = now + beepOnMs;
    }
  }
}

// Starts the RFID reader and checks it answers. If it doesn't (unsoldered or
// unplugged), RFID is skipped and the other modules keep working.
bool checkAndInitRfid(bool logIfMissing) {
  rfid.PCD_Init();
  byte version = rfid.PCD_ReadRegister(MFRC522::VersionReg);
  if (version == 0x00 || version == 0xFF) {
    rfidAvailable = false;
    if (logIfMissing) {
      Serial.println("[DOOR] RFID not detected (unsoldered/disconnected) -> skipping RFID, other modules active.");
    }
    return false;
  }
  rfidAvailable = true;
  Serial.printf("[DOOR] RFID ready. Firmware: 0x%02X\n", version);
  return true;
}

void setDoorOpen(bool open) {
  if (open == doorOpen) return;
  doorOpen = open;
  doorServo.write(open ? DOOR_OPEN_ANGLE : DOOR_LOCKED_ANGLE);
  if (open) doorOpenedAtMs = millis();
  doorChanged = true;
  Serial.printf("[DOOR] Door -> %s\n", open ? "OPEN" : "LOCKED");
}

// Converts the card UID to text like "A1 B2 C3 D4".
String readCardUid() {
  String uid = "";
  for (byte i = 0; i < rfid.uid.size; i++) {
    if (i > 0) uid += " ";
    if (rfid.uid.uidByte[i] < 0x10) uid += "0";
    uid += String(rfid.uid.uidByte[i], HEX);
  }
  uid.toUpperCase();
  return uid;
}

// Checks if a card is held at the reader.
void checkRfidCard() {
  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) return;

  doorLastCardUid = readCardUid();
  rfid.PICC_HaltA();
  doorChanged = true;
  Serial.printf("[DOOR] Card scanned: %s\n", doorLastCardUid.c_str());

  if (doorLastCardUid == DOOR_AUTHORIZED_UID) {
    doorLastAccess = "granted";
    doorAlertActive = false;
    startBeep(1, 150, 0);
    Serial.println("[DOOR] Access granted -> Opening");
    setDoorOpen(true);
    doorCommandNeedsSync = true;
  } else {
    doorLastAccess = "denied";
    doorAlertActive = true;
    doorDeniedAtMs = millis();
    startBeep(2, 120, 100);
    Serial.println("[DOOR] Access denied");
  }
  rfid.PCD_StopCrypto1();
}

// Writes commands/lock so it matches what the ESP32 did by itself.
void syncDoorCommand() {
  const char *value = doorOpen ? "OPEN" : "LOCKED";
  if (Firebase.setString(fbdo, "/devices/door_module/commands/lock", value)) {
    doorCommandNeedsSync = false;
  } else {
    Serial.printf("[FIREBASE] door_module: command sync failed (%s)\n", fbdo.errorReason().c_str());
  }
}

// Reads commands and settings from Firebase.
void readDoorFromFirebase() {
  if (!readModuleData("door_module")) return;
  FirebaseJson &json = fbdo.jsonObject();

  String lockCommand = jsonString(json, "commands/lock", doorOpen ? "OPEN" : "LOCKED");
  bool autoLock = jsonBool(json, "settings/autoLock", DOOR_DEFAULT_AUTO_LOCK);
  int autoLockSec = jsonInt(json, "settings/autoLockSec", DOOR_DEFAULT_AUTO_LOCK_SEC);

  if (lockCommand == "OPEN" && !doorOpen) {
    Serial.println("[DOOR] App command: OPEN");
    setDoorOpen(true);
  } else if (lockCommand == "LOCKED" && doorOpen) {
    Serial.println("[DOOR] App command: LOCK");
    setDoorOpen(false);
  }

  if (autoLock != doorAutoLock || autoLockSec != doorAutoLockSec) {
    doorAutoLock = autoLock;
    doorAutoLockSec = autoLockSec;
    Serial.printf("[DOOR] New settings: autoLock=%d after %ds\n", autoLock, autoLockSec);
  }
}

// Sends the door state to Firebase (one request).
void sendDoorToFirebase() {
  FirebaseJson json;
  json.set("sensors/lastCardUid", doorLastCardUid);
  json.set("sensors/lastAccess", doorLastAccess);
  json.set("status/lockState", doorOpen ? "OPEN" : "LOCKED");
  json.set("alerts/active", doorAlertActive);
  json.set("alerts/message", doorAlertActive ? "Unknown RFID card: " + doorLastCardUid : "");

  doorLastSendMs = millis();
  if (sendModuleData("door_module", json)) {
    doorChanged = false;
    Serial.printf("[DOOR] sent: door=%s lastCard=%s access=%s alert=%d\n",
                  doorOpen ? "OPEN" : "LOCKED", doorLastCardUid.c_str(),
                  doorLastAccess.c_str(), doorAlertActive);
  }
}

void setupDoorModule() {
  pinMode(DOOR_BUZZER_PIN, OUTPUT);
  digitalWrite(DOOR_BUZZER_PIN, LOW);

  doorServo.attach(DOOR_SERVO_PIN);
  doorServo.write(DOOR_LOCKED_ANGLE);

  SPI.begin(DOOR_RFID_SCK_PIN, DOOR_RFID_MISO_PIN, DOOR_RFID_MOSI_PIN, DOOR_RFID_SS_PIN);
  doorLastRfidRetryMs = millis();
  checkAndInitRfid(true);
  Serial.println("[DOOR] Module started (RFID SS=5 RST=21, door servo=13, buzzer=14)");
}

void runDoorModule() {
  unsigned long now = millis();

  // 1. Read the RFID reader (or re-check it every 5 s if it was missing)
  if (!rfidAvailable) {
    if (now - doorLastRfidRetryMs >= DOOR_RFID_RETRY_MS) {
      doorLastRfidRetryMs = now;
      checkAndInitRfid(false);
    }
  } else if (now - doorLastRfidMs >= DOOR_RFID_INTERVAL_MS) {
    doorLastRfidMs = now;
    checkRfidCard();
  }

  // 2. Timers: buzzer, auto-lock, clear the alert after 10 s
  updateBuzzer(now);
  if (doorOpen && doorAutoLock && now - doorOpenedAtMs >= (unsigned long)doorAutoLockSec * 1000UL) {
    Serial.println("[DOOR] Auto-lock");
    setDoorOpen(false);
    doorCommandNeedsSync = true;
  }
  if (doorAlertActive && now - doorDeniedAtMs >= DOOR_ALERT_SHOW_MS) {
    doorAlertActive = false;
    doorChanged = true;
  }

  // 3. Firebase. The sync goes first, so a read can't undo what the ESP32 just did.
  if (!cloudReady()) return;
  if (doorCommandNeedsSync) syncDoorCommand();
  if (!doorCommandNeedsSync && now - doorLastReadMs >= READ_INTERVAL_MS) {
    doorLastReadMs = now;
    readDoorFromFirebase();
  }
  if (timeToSend(doorChanged, doorLastSendMs)) {
    sendDoorToFirebase();
  }
}

#endif
