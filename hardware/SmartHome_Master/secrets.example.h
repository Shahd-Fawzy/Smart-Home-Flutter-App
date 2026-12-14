/**
 * secrets.example.h  (SmartHome_Master)
 * ------------------------------------------------------------------
 * 1. Copy this file to  secrets.h  (same folder).
 * 2. Fill in your own values.
 * 3. NEVER commit secrets.h  (hardware/.gitignore already blocks it).
 *
 * The ESP32 signs in to Firebase with its OWN email/password user
 * (Firebase Console > Authentication > Users > Add user), so the
 * database rules can stay "only logged-in users".
 */
#pragma once

#define WIFI_SSID     "your-wifi-name"
#define WIFI_PASSWORD "your-wifi-password"

// Same Firebase project as the Flutter app (see lib/firebase_options.dart).
// The web API key is not a secret: it only identifies the project.
#define API_KEY      "AIzaSyD7HGODh0EqywMXUbMBMmscsAI9f2mTd_c"
#define DATABASE_URL "https://smart-home-project-bf1ba-default-rtdb.europe-west1.firebasedatabase.app"

#define DEVICE_EMAIL    "esp32-device@example.com"
#define DEVICE_PASSWORD "device-password"
