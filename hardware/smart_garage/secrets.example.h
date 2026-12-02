/**
 * secrets.example.h
 * ------------------------------------------------------------------
 * 1. Copy this file to  secrets.h  (same folder).
 * 2. Fill in your own values.
 * 3. NEVER commit secrets.h  (hardware/.gitignore already blocks it).
 *
 * The ESP32 signs in to Firebase with its OWN email/password user
 * (Firebase Console -> Authentication -> Users -> Add user), e.g.
 * "garage-device@smarthome.com". Do not reuse a person's account.
 */
#pragma once

#define WIFI_SSID        "your-wifi-name"
#define WIFI_PASSWORD    "your-wifi-password"

// Web API key: Firebase Console -> Project settings -> General
// (same value as apiKey in lib/firebase_options.dart)
#define FIREBASE_API_KEY "PASTE_WEB_API_KEY"

// Realtime Database host, WITHOUT "https://" and WITHOUT a trailing slash.
#define FIREBASE_DB_URL  "smart-home-project-bf1ba-default-rtdb.europe-west1.firebasedatabase.app"

#define FIREBASE_USER_EMAIL    "garage-device@smarthome.com"
#define FIREBASE_USER_PASSWORD "device-password"
