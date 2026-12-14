# smarthome_flutter

One Flutter app + one shared Firebase Realtime Database + several ESP32 modules (IoT Final Project, Fall 2026).

## 0. Integrated build (read this first)

All four modules now run on **one ESP32** with the sketch `hardware/SmartHome_Master/` (`SmartHome_Master.ino` + `DoorModule.h`, `RoomModule.h`, `GarageModule.h`, `RainModule.h`; copy `secrets.example.h` to `secrets.h` and fill in your WiFi and ESP32 account before uploading). The standalone sketches in `hardware/` below are the garage/rain authors' earlier single-module versions; they use different pins and are **not** used in the one-ESP32 build.

Firebase structure used by both the ESP32 and the app (`/devices/<module>/...`):

| Module | sensors (ESP32 → app) | status (ESP32 → app) | alerts | commands (app → ESP32) | settings (app → ESP32, default) |
|---|---|---|---|---|---|
| `door_module` | `lastCardUid`, `lastAccess` | `lockState`, `lastSeen` | unknown card | `lock` = `"OPEN"`/`"LOCKED"` | `autoLock` (true), `autoLockSec` (3) |
| `room_module` | `lightLevel`, `isDark` | `led`, `curtainState`, `mode`, `lastSeen` | – | `mode`, `led`, `curtainOpen` | `darkThreshold` (2000) |
| `garage_module` | `distanceCm`, `carDetected`, `occupied`, `sensorOk` | `gateState`, `mode`, `lastSeen` | sensor fault | `mode`, `gateOpen` | `openThresholdCm` (15), `occupiedThresholdCm` (8), `autoCloseDelaySec` (3), `occupiedHoldSec` (3) |
| `rain_module` | `rainRaw`, `rainPercent`, `isRaining`, `sensorOk` | `windowState`, `closedByRain`, `mode`, `lastSeen` | rain / sensor fault | `mode`, `roofClosed` | `rainThresholdPercent` (46), `autoReopen` (true), `reopenDelaySec` (5) |

* `lastSeen` is the Firebase server time in ms; a module counts as offline after 20 s without it. The ESP32 sends each module's data in one request when something changes (at most once per second) and at least every 5 s, and reads `commands` + `settings` every 2 s.
* `docs/database.rules.example.json`: security rules (only logged-in users; the ESP32 logs in with its own email/password account). `docs/database_seed.json`: optional starting commands/settings to import into an empty database.
* The device-info rows on the garage/rain screens (IP, RSSI, uptime, firmware) show `-` in the integrated build; the master sketch does not send them.

This README keeps a running log of the integration work. The section **"Smart Garage & Smart Rain/Window — integration log"** was added by the garage/rain team members; the other modules (room, climate, ...) belong to their owners and were not modified.

- [1. What was added](#1-what-was-added)
- [2. Firebase data structure](#2-firebase-data-structure)
- [3. Hardware](#3-hardware)
- [4. Flutter app](#4-flutter-app)
- [5. Security rules & Firebase users](#5-security-rules--firebase-users)
- [6. Testing notes](#6-testing-notes)
- [7. Things we noticed in the shared code (not changed)](#7-things-we-noticed-in-the-shared-code-not-changed)
- [8. Git: stage, commit, push](#8-git-stage-commit-push)
- [9. Change log](#9-change-log)

---

## 1. What was added

Two subsystems, each with ESP32 firmware and its own Flutter card + screen:

| Module | Sensor | Actuator | Firebase node | App |
|---|---|---|---|---|
| **Smart Garage / Parking Door** | HC-SR04 ultrasonic | SG90 servo (barrier) + LED | `devices/garage_module` | `GarageCard`, `GarageScreen` |
| **Smart Rain & Window Monitoring** | Raindrop sensor (analog) | SG90 servo (window) + onboard LED | `devices/rain_module` | `RainWindowCard`, `RainWindowScreen` |

New files (nothing else in the repo was rewritten):

```
hardware/
  .gitignore                          # blocks secrets.h
  smart_garage/
    smart_garage.ino                  # ESP32 firmware (garage)
    garage_logic.h                    # pure decision logic (unit-tested on a PC)
    secrets.example.h                 # copy to secrets.h (never committed)
  smart_rain_window/
    smart_rain_window.ino             # ESP32 firmware (rain + window)
    rain_logic.h
    secrets.example.h
  tests/
    test_garage_logic.cpp             # g++ host tests
    test_rain_logic.cpp
docs/
  database.rules.example.json         # security rules for our two nodes
lib/
  models/      parse_utils.dart  module_status.dart  garage_state.dart  rain_window_state.dart
  services/    garage_service.dart  rain_window_service.dart  connection_service.dart
  widgets/     garage_card.dart  rain_window_card.dart  online_indicator.dart  alert_banner.dart
               info_tile.dart  setting_slider.dart  module_stream_builder.dart
               connection_banner.dart  command_feedback.dart
  screens/     garage_screen.dart  rain_window_screen.dart
```

**The only existing file that was edited** is `lib/screens/dashboard_screen.dart`: two imports were added and the two *placeholder* cards for `garage_module` / `rain_module` (a plain on/off switch each) were replaced by `const GarageCard()` and `const RainWindowCard()`. The room and climate parts of that file are byte-for-byte unchanged. No new packages were added to `pubspec.yaml`.

The keys the placeholder dashboard already used were **kept**, so nothing breaks if a teammate's code or notes refer to them: `garage_module/sensors/carDetected`, `garage_module/commands/gateOpen`, `rain_module/sensors/isRaining`, `rain_module/commands/roofClosed`.

---

## 2. Firebase data structure

Same convention as the rest of the project: `devices/<module>/{sensors,commands,settings,status}` (+ `alerts`).

```jsonc
devices/garage_module
├── sensors
│   ├── distanceCm      12.4          // float, cm (ESP32 -> cloud)
│   ├── carDetected     true          // car closer than openThresholdCm
│   ├── occupied        false         // car parked (closer than occupiedThresholdCm for occupiedHoldSec)
│   └── sensorOk        true
├── status
│   ├── gateState       "OPEN"        // "OPEN" | "CLOSED"  (real barrier position)
│   ├── mode            "auto"
│   ├── lastSeen        1796000000000 // Firebase SERVER timestamp, ms  (heartbeat every <= 2 s)
│   ├── ip, rssi, uptimeSec, wifiReconnects, fw
├── alerts
│   ├── active          false         // true on sensor fault
│   └── message         ""
├── commands                          // app -> ESP32
│   ├── mode            "auto"        // "auto" | "manual"
│   └── gateOpen        false         // obeyed only in manual mode
└── settings                          // app -> ESP32 (automation thresholds)
    ├── openThresholdCm      20       // 5..100
    ├── occupiedThresholdCm  8        // 2..50  (< openThresholdCm)
    ├── autoCloseDelaySec    5        // 1..60
    └── occupiedHoldSec      3        // 1..30

devices/rain_module
├── sensors
│   ├── rainRaw         3890          // raw 12-bit ADC (dry ~4095, wet lower)
│   ├── rainPercent     4             // 0..100 wetness
│   ├── isRaining       false
│   └── sensorOk        true
├── status
│   ├── windowState     "OPEN"        // "OPEN" | "CLOSED"
│   ├── closedByRain    false
│   ├── mode, lastSeen, ip, rssi, uptimeSec, wifiReconnects, fw
├── alerts
│   ├── active          false         // true while raining or on sensor fault
│   └── message         ""
├── commands
│   ├── mode            "auto"        // "auto" | "manual"
│   └── roofClosed      false         // true = close window (manual mode only)
└── settings
    ├── rainThresholdPercent 30       // 5..90 in the app
    ├── autoReopen           false    // re-open when rain stops (only if closed by rain)
    └── reopenDelaySec       30       // 5..300
```

* **Online/offline** = `status/lastSeen` younger than 20 s. `lastSeen` is written with Firebase's server timestamp, so the ESP32 needs no NTP and phone/ESP32 clocks do not have to agree (the phone clock should still be roughly right). The app also accepts epoch *seconds* like the example in the course PDF.
* On first boot each ESP32 **creates any missing `commands/` and `settings/` keys with defaults**, so the app shows sensible values immediately.

---

## 3. Hardware

### 3.1 Wiring

> ESP32 DevKit (30/38 pin). The pins are constants at the top of each `.ino` — change them there if your wiring differs.

**Smart Garage**

| Part | Part pin | ESP32 |
|---|---|---|
| HC-SR04 | VCC | 5V (VIN) |
| HC-SR04 | GND | GND |
| HC-SR04 | TRIG | GPIO25 |
| HC-SR04 | ECHO | **1 kΩ → GPIO26**, and GPIO26 **→ 2 kΩ → GND** (divider: ECHO is 5 V, the ESP32 is 3.3 V) |
| SG90 servo | signal (orange) | GPIO18 |
| SG90 servo | red / brown | 5V (VIN) / GND |
| LED | anode via 220 Ω | GPIO27 (cathode → GND) |

**Smart Rain & Window**

| Part | Part pin | ESP32 |
|---|---|---|
| Raindrop module | VCC | **3.3V** (keeps AO within the ADC range) |
| Raindrop module | GND | GND |
| Raindrop module | AO | GPIO34 (ADC1 — ADC2 does not work while WiFi is on) |
| SG90 servo | signal | GPIO19 (differs from the garage servo's GPIO18, so both modules can share one ESP32) |
| SG90 servo | red / brown | 5V (VIN) / GND |
| LED | onboard | GPIO2 (on while raining) |

All grounds must be common. If the ESP32 resets when the servo moves (brown-out), power the servo from a separate 5 V supply and join the grounds.

### 3.2 Build & flash

1. Arduino IDE → Boards Manager: **esp32 by Espressif** (core 3.x). Board: *ESP32 Dev Module*.
2. Library Manager: **Firebase Arduino Client Library for ESP8266 and ESP32** (Mobizt, 4.4.x) and **ESP32Servo** (3.x).
3. In the sketch folder copy `secrets.example.h` → `secrets.h` and fill in WiFi + Firebase values (`secrets.h` is git-ignored).
4. In Firebase Console → Authentication → *Add user*: create **one account per ESP32** (e.g. `garage-device@…`, `rain-device@…`) and put it in `secrets.h`. Email/Password sign-in must be enabled.
5. Open `hardware/smart_garage/smart_garage.ino` (or `smart_rain_window`), upload, open Serial Monitor at **115200**.
6. Rain module only: calibrate `RAIN_DRY_RAW` / `RAIN_WET_RAW` at the top of the sketch — read `raw=` in the serial log with a dry and a wet sensor.

### 3.3 How the firmware is built

* **Two execution contexts, no blocking in the control path.** `loop()` (core 1) samples the sensor, runs the decision logic, moves the servo and drives the LED using `millis()` only. All WiFi/Firebase work runs in a separate FreeRTOS task on core 0, so a slow or dead network can never freeze the barrier/window. The two sides exchange data through small structs protected by a spin-lock.
* **HC-SR04 is read by interrupt** (no `pulseIn`), median-of-3 filtered. "No echo at all" = wiring fault → `sensorOk=false` after 10 consecutive misses; "echo too long" = nothing in range (valid, far away).
* **Servo moves 1° / 15 ms** (smooth, non-blocking).
* **WiFi reconnect:** the cloud task retries every 10 s, counts reconnects (`status/wifiReconnects`) and the control loop keeps working offline. The Firebase library refreshes the auth token itself.
* **Thresholds come from Firebase** (`settings/*`, re-read every 4 s) — nothing is hard-coded except hardware calibration. Commands are polled every 1 s (reaction ≈ 1–2 s). Telemetry is pushed in one request on change (min 500 ms) and at least every 2 s (heartbeat).
* **Serial log** examples:
  `[GARAGE] d=14.2cm car=1 occupied=0 gate=OPEN mode=auto sensor=ok wifi=up` ·
  `[RAIN] raw=2100 wet=72% raining=1 window=CLOSED mode=auto sensor=ok wifi=up` ·
  `[WiFi] connection lost` / `[WiFi] (re)connecting …`

### 3.4 Automation logic

**Garage** (sensor at the back wall looking at the entrance)

| Condition | Result |
|---|---|
| `occupiedThresholdCm < d ≤ openThresholdCm` (car approaching) | barrier **opens** immediately |
| `d ≤ occupiedThresholdCm` for `occupiedHoldSec` | `occupied = true` |
| No car approaching for `autoCloseDelaySec` (parked or left) | barrier **closes** |
| Sensor fault | never auto-opens; barrier fail-safes to closed; alert in the app |
| `mode = manual` | barrier follows `commands/gateOpen` only |

LED: solid = occupied · slow blink = barrier open · fast blink = sensor fault · off = free & closed. 2 cm hysteresis avoids flicker at the thresholds.

**Rain & window**

| Condition | Result |
|---|---|
| wetness ≥ `rainThresholdPercent` for 2 s | `isRaining = true` → alert + window **closes** (auto mode) |
| wetness < threshold − 5 % for 2 s | `isRaining = false` |
| dry for `reopenDelaySec` **and** `autoReopen` **and** closed by rain | window re-opens |
| Sensor fault (raw ≈ 0 for 1 s) | keeps last state; alert in the app |
| `mode = manual` | window follows `commands/roofClosed`; rain only raises the alert |

---

## 4. Flutter app

* **Dashboard** now shows a live **Garage** card and a live **Rain & Window** card (ONLINE/OFFLINE pill, readings, red alert banner, quick open/close button). Tap a card for its screen.
* **Detail screens** (`GarageScreen`, `RainWindowScreen`): live status, Auto/Manual switch, big open/close button, **automation sliders** with *Save to device* / *Discard*, device info (IP, RSSI, uptime, reconnects, last seen, firmware).
* **Pressing open/close in auto mode switches the module to manual** in the same atomic write (multi-path `update`), and *Back to auto* returns control to the sensor logic.
* **States handled:** loading spinner · error with *Retry* · empty ("module never reported") · module offline (controls disabled so a stale command can't fire later) · phone offline (banner on the detail screens) · failed/timed-out writes (SnackBar).
* **Architecture:** Firebase code only in `services/`; parsing in `models/` (defensive, tolerant of int/double and missing keys); widgets/screens contain no Firebase calls. The streams live in `State` objects, so the dashboard re-rendering every second never re-subscribes.

Run: `flutter pub get && flutter run` (the project already contains `firebase_options.dart`).

---

## 5. Security rules & Firebase users

Only signed-in users should read/write (course requirement). `docs/database.rules.example.json` contains `auth != null` plus type/range validation for **our two nodes** — merge it into the team's existing rules (Firebase Console → Realtime Database → Rules) rather than replacing them.

Each ESP32 signs in with its own Auth user (see 3.2 step 4); no credentials live in the repo (`secrets.h` is ignored).

---

## 6. Testing notes

### 6.1 What was verified while preparing this change

| Check | Result |
|---|---|
| `garage_logic.h` host unit tests (approach/open, auto-close, parked/occupied, hysteresis, sensor fault, manual, custom thresholds, LED patterns) — `g++ -std=c++17 hardware/tests/test_garage_logic.cpp` | **pass** |
| `rain_logic.h` host unit tests (calibration maths, 2 s debounce, auto-close, re-open on/off, hysteresis, manual override, custom threshold, sensor fault) — `g++ -std=c++17 hardware/tests/test_rain_logic.cpp` | **pass** |
| Independent read-through of all new Dart files for compile/null-safety/API errors, and firmware↔app key/type cross-check | no errors found; findings fixed |
| Edited-file diff vs. the original zip | only `dashboard_screen.dart` differs (see §1) |
| `flutter analyze` / `flutter run` / compiling the `.ino` files / running on real ESP32 boards | **NOT run in the environment this was prepared in** (no Flutter/Arduino toolchain, no hardware). **Do these first — see 6.2.** |

### 6.2 Test checklist to run on the real setup (fill in the Result column)

Build checks: `flutter pub get` · `flutter analyze` · compile both sketches in the Arduino IDE (note any library-version API differences).

| # | Test | Expected | Result |
|---|---|---|---|
| G1 | Power garage ESP32 | Serial shows WiFi connected + `[FB] signing in`; `devices/garage_module` appears in Firebase with `sensors/ status/ alerts/ commands/ settings/` | ☐ |
| G2 | Hand/toy car at ~15 cm | `carDetected=true`, barrier opens within ~1 s, app card updates live | ☐ |
| G3 | Move car away | barrier closes after `autoCloseDelaySec` (5 s) | ☐ |
| G4 | Hold car < 8 cm for > 3 s | `occupied=true`, LED solid, barrier closes behind it, app shows *Occupied* | ☐ |
| G5 | App: *Open barrier* in auto mode | mode becomes manual, barrier opens within ~2 s; *Back to auto* restores sensor control | ☐ |
| G6 | App: change *open distance* to 40 cm → Save | serial prints new `[CFG] open=40cm` within ~4 s; barrier now opens at 40 cm | ☐ |
| G7 | Unplug HC-SR04 | after ~1 s `sensorOk=false`, red alert in app, LED fast blink, barrier closes | ☐ |
| G8 | Turn off phone hotspot / router for 30 s, turn back on | serial `[WiFi] connection lost` → reconnects, `wifiReconnects` increments, barrier logic kept working offline; app shows OFFLINE then ONLINE | ☐ |
| G9 | Unplug the ESP32 | app pill turns OFFLINE within ~20 s, controls disabled | ☐ |
| R1 | Power rain ESP32 | `devices/rain_module` appears, window starts OPEN | ☐ |
| R2 | A few drops on the sensor, hold > 2 s | `isRaining=true`, LED on, **red alert in app**, window servo closes | ☐ |
| R3 | Dry the sensor | `isRaining=false` after ~2 s; window stays closed (autoReopen off) | ☐ |
| R4 | App: enable *Re-open when rain stops*, delay 10 s → Save; repeat R2/R3 | window re-opens ~10 s after dry | ☐ |
| R5 | App: change *rain threshold* 30 → 70 → Save | less sensitive; light moisture no longer triggers | ☐ |
| R6 | App: *Manual* → *Open window* while wet | window opens, alert stays (rain does not override manual) | ☐ |
| R7 | Disconnect the sensor VCC | `sensorOk=false`, alert "Rain sensor not responding" | ☐ |
| R8 | WiFi drop test as G8 | reconnects; servo logic unaffected | ☐ |
| A1 | Both cards on the dashboard | update without any refresh; room & climate cards unaffected | ☐ |
| A2 | Airplane mode on phone | banner on detail screens; commands show the "not confirmed / queued" message | ☐ |

---

## 7. Things we noticed in the shared code (not changed)

These are in teammates' files, so they were deliberately left alone — worth raising with the team before submission:

1. `lib/screens/login_screen.dart` **pre-fills `admin@smarthome.com` / `123456`** in the text fields. The project requirements say *no passwords or credentials hard-coded in the code* — remove the default text.
2. `test/widget_test.dart` is the Flutter template test and does not compile against this app (`MyApp` / counter) → `flutter test` fails.
3. `pubspec.yaml` has `material_ui` but the app code imports `package:flutter/material.dart`; the leftover `flutter_application_1/` folder is an unused template app.
4. `lib/firebase_options.dart` contains the web/Android API key — normal for Firebase client apps, but make sure Realtime Database rules require auth (see §5).

---

## 8. Git: stage, commit, push

This zip did not contain the `.git` folder, so copy the new files into your normal clone of `https://github.com/Shahd-Fawzy/Smart-Home-Flutter-App.git` first.

```bash
# 0. go to your clone and make sure it is current
cd Smart-Home-Flutter-App
git checkout main
git pull origin main

# 1. work on a branch (safer for a shared repo)
git checkout -b feature/garage-rain-modules

# 2. copy the new project files over the clone, e.g. unzip the delivered archive elsewhere and:
#    cp -r <unzipped>/Smart-Home-Flutter-App-main/{hardware,docs,lib,README.md} .
#    (Windows: copy the same folders with Explorer / robocopy, "replace" when asked)

# 3. review exactly what changed
git status
git diff lib/screens/dashboard_screen.dart      # should show only 2 imports + 2 cards

# 4. stage ONLY the intended files
git add hardware docs README.md lib

# 5. safety check: secrets.h must NOT be listed here
git status --short | grep -i secrets || echo "OK: no secrets staged"

# 6. commit
git commit -m "Add Smart Garage and Smart Rain/Window modules (ESP32 firmware + Flutter UI)"

# 7. bring in teammates' latest work, then push
git pull --rebase origin main        # if dashboard_screen.dart conflicts: keep teammates' changes and keep our two cards/imports, then
                                     #   git add lib/screens/dashboard_screen.dart && git rebase --continue
git push -u origin feature/garage-rain-modules
```

Then open a Pull Request on GitHub (or, if the team pushes straight to main: `git checkout main && git merge feature/garage-rain-modules && git push origin main`).

If you did **not** create `secrets.h` inside the repo folder there is nothing to worry about; if you did, `hardware/.gitignore` already excludes it.

---

## 9. Change log

| Step | Change |
|---|---|
| 1 | Inspected the project: Flutter app (login, dashboard, `FirebaseService`, `RoomCard`), shared RTDB `devices/<module>/{sensors,commands}`, placeholder cards for `garage_module` and `rain_module`. No hardware code was in the zip. |
| 2 | Designed the data contract for both modules (§2), keeping the placeholder keys. |
| 3 | Wrote garage firmware + pure logic header + host unit tests. |
| 4 | Wrote rain/window firmware + pure logic header + host unit tests. |
| 5 | Added Flutter models, services, widgets and screens for both modules (new files only). |
| 6 | Edited `dashboard_screen.dart`: replaced the two placeholder cards with `GarageCard` / `RainWindowCard` (2 imports + 2 lines). |
| 7 | Independent review of the Dart code; fixed: misleading offline-write message, un-editable `occupiedHoldSec`, duplicate connection banners. |
| 8 | Added example security rules and this documentation. |

---

## 7. Follow-up fixes (review pass)

| # | Change | File(s) |
|---|---|---|
| 1 | Rain servo moved from GPIO18 to **GPIO19** so the garage and rain modules no longer clash if wired to one ESP32 | `hardware/smart_rain_window/smart_rain_window.ino`, README wiring table |
| 2 | Removed the default Flutter counter test (it referenced a non-existent `MyApp` and broke `flutter test`); replaced by real unit tests for the models | deleted `test/widget_test.dart`; added `test/module_status_test.dart`, `test/garage_state_test.dart`, `test/rain_window_state_test.dart` |
| 3 | Removed the pre-filled login email/password (requirement: no hard-coded credentials). Only the two `TextEditingController(...)` initialisers changed — no other login logic was touched | `lib/screens/login_screen.dart` |
| 4 | Replaced `if (action != null) action!` with the null-aware element `?action` (analyzer hint `use_null_aware_elements`) | `lib/widgets/module_stream_builder.dart` |

Run all checks: `flutter pub get`, `flutter analyze lib`, `flutter test`, and the C++ logic tests in `hardware/tests/`.
