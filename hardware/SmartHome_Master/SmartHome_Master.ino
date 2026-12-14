/*
 * ============================================================================
 *  SMART HOME MASTER  --  one ESP32 running all four modules
 *  Team members: <STUDENT NAME 1>, <STUDENT NAME 2>, <STUDENT NAME 3>, <STUDENT NAME 4>
 * ============================================================================
 *  Modules (one tab each):
 *    RoomModule.h    -> /devices/room_module    (LDR, LED, curtain servo)
 *    DoorModule.h    -> /devices/door_module    (RFID, door servo, buzzer/LED)
 *    GarageModule.h  -> /devices/garage_module  (ultrasonic, gate servo)
 *    RainModule.h    -> /devices/rain_module    (rain sensor, window servo)
 *
 *  Every module uses the same Firebase layout:
 *    /devices/<module>/sensors/...   ESP32 -> app   (readings)
 *    /devices/<module>/status/...    ESP32 -> app   (actuator state, mode, lastSeen)
 *    /devices/<module>/alerts/...    ESP32 -> app   (active, message)
 *    /devices/<module>/commands/...  app -> ESP32   (control)
 *    /devices/<module>/settings/...  app -> ESP32   (automation thresholds)
 *
 *  Libraries (Arduino Library Manager):
 *    - "Firebase ESP32 Client" by Mobizt (4.4.x)
 *    - "ESP32Servo"
 *    - "MFRC522" by GithubCommunity (door module)
 *  Board: "ESP32 Dev Module". If the sketch is too big, choose
 *  Tools > Partition Scheme > "Huge APP (3MB No OTA/1MB SPIFFS)".
 * ============================================================================
 */

#include <WiFi.h>
#include <FirebaseESP32.h>
#include <addons/TokenHelper.h>  // prints the Firebase sign-in progress

// ================= 1. WIFI & FIREBASE SETTINGS ===============================
// WiFi name/password and the ESP32's Firebase account live in secrets.h,
// which is NOT committed (hardware/.gitignore). Copy secrets.example.h to
// secrets.h in this folder and fill in your own values before uploading.
#include "secrets.h"

// ================= 2. SHARED FIREBASE OBJECTS ===============================
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

// ================= 3. SHARED TIMING (used by every module) ==================
const unsigned long SEND_MIN_INTERVAL_MS  = 1000;  // send at most once per second per module
const unsigned long HEARTBEAT_INTERVAL_MS = 5000;  // always send (lastSeen) at least every 5 s
const unsigned long READ_INTERVAL_MS      = 2000;  // read commands + settings every 2 s
const unsigned long WIFI_CHECK_INTERVAL_MS = 5000;

// ================= 4. SHARED HELPERS (used by every module) =================

// True when WiFi is up and Firebase is signed in.
bool cloudReady() {
  return WiFi.status() == WL_CONNECTED && Firebase.ready();
}

// Should a module send now? Yes if something changed (max once per second)
// or if the heartbeat time has passed.
bool timeToSend(bool changed, unsigned long lastSendMs) {
  unsigned long sinceLastSend = millis() - lastSendMs;
  if (changed && sinceLastSend >= SEND_MIN_INTERVAL_MS) return true;
  return sinceLastSend >= HEARTBEAT_INTERVAL_MS;
}

// Writes the module's data to /devices/<module> in ONE request and adds
// status/lastSeen using the Firebase server time (milliseconds).
bool sendModuleData(const char *module, FirebaseJson &json) {
  json.set("status/lastSeen/.sv", "timestamp");
  String path = String("/devices/") + module;
  if (Firebase.updateNode(fbdo, path, json)) return true;
  Serial.printf("[FIREBASE] %s: send failed (%s)\n", module, fbdo.errorReason().c_str());
  return false;
}

// Reads the whole /devices/<module> node in ONE request.
// After it returns true, use fbdo.jsonObject() to read the values.
bool readModuleData(const char *module) {
  String path = String("/devices/") + module;
  if (Firebase.getJSON(fbdo, path)) return true;
  Serial.printf("[FIREBASE] %s: read failed (%s)\n", module, fbdo.errorReason().c_str());
  return false;
}

// Small helpers to read one value from the JSON, with a default if missing.
int jsonInt(FirebaseJson &json, const char *path, int defaultValue) {
  FirebaseJsonData result;
  json.get(result, path);
  return result.success ? result.intValue : defaultValue;
}

float jsonFloat(FirebaseJson &json, const char *path, float defaultValue) {
  FirebaseJsonData result;
  json.get(result, path);
  return result.success ? result.floatValue : defaultValue;
}

bool jsonBool(FirebaseJson &json, const char *path, bool defaultValue) {
  FirebaseJsonData result;
  json.get(result, path);
  return result.success ? result.boolValue : defaultValue;
}

String jsonString(FirebaseJson &json, const char *path, const String &defaultValue) {
  FirebaseJsonData result;
  json.get(result, path);
  return result.success ? result.stringValue : defaultValue;
}

// ================= 5. MODULE TABS ===========================================
// Included after the helpers above so every module can use them.
#include "RoomModule.h"
#include "DoorModule.h"
#include "GarageModule.h"
#include "RainModule.h"

// ================= 6. WIFI ==================================================

// Called once in setup(). Waits at most 15 s, then continues so the
// automation still works without WiFi (checkWiFi() keeps retrying).
void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("[WiFi] Connecting");
  unsigned long startMs = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startMs < 15000) {
    Serial.print(".");
    delay(500);  // only in setup(), never in loop()
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n[WiFi] Connected, IP: " + WiFi.localIP().toString());
  } else {
    Serial.println("\n[WiFi] Not connected yet - will keep retrying in loop()");
  }
}

// Called every loop. Every 5 s: if WiFi dropped, ask it to reconnect.
void checkWiFi() {
  static unsigned long lastCheckMs = 0;
  static bool wasConnected = true;
  if (millis() - lastCheckMs < WIFI_CHECK_INTERVAL_MS) return;
  lastCheckMs = millis();

  bool connected = (WiFi.status() == WL_CONNECTED);
  if (!connected) {
    Serial.println("[WiFi] Connection lost - reconnecting... (modules keep working offline)");
    WiFi.reconnect();
  } else if (!wasConnected) {
    Serial.println("[WiFi] Reconnected, IP: " + WiFi.localIP().toString());
  }
  wasConnected = connected;
}

// ================= 7. SETUP & LOOP ==========================================
void setup() {
  Serial.begin(115200);
  Serial.println("\n=== Smart Home Master starting ===");

  // Start the hardware first so the house works even without WiFi.
  setupRoomModule();
  setupDoorModule();
  setupGarageModule();
  setupRainModule();

  connectWiFi();

  config.api_key = API_KEY;
  config.database_url = DATABASE_URL;
  auth.user.email = DEVICE_EMAIL;
  auth.user.password = DEVICE_PASSWORD;
  config.token_status_callback = tokenStatusCallback;  // from TokenHelper.h
  fbdo.setBSSLBufferSize(4096, 1024);
  fbdo.setResponseSize(2048);
  Firebase.begin(&config, &auth);
  Serial.println("[FIREBASE] Signing in as " DEVICE_EMAIL);
}

void loop() {
  checkWiFi();

  // Each module: read sensor -> automation/commands -> talk to Firebase.
  // No delay() anywhere: every step is timed with millis().
  runRoomModule();
  runDoorModule();
  runGarageModule();
  runRainModule();
}
