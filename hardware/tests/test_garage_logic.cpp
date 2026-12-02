// Host-side unit tests for garage_logic.h  (no ESP32 needed)
//   g++ -std=c++17 -Wall hardware/tests/test_garage_logic.cpp -o /tmp/test_garage && /tmp/test_garage
#include <cassert>
#include <cstdio>
#include "../smart_garage/garage_logic.h"

static GarageSettings S;  // defaults: open 20, occupied 8, close 5 s, hold 3 s

static void tick(GarageController& c, uint32_t& t, uint32_t dtMs, bool ok, float d,
                 bool manual = false, bool manualOpen = false) {
  for (uint32_t i = 0; i < dtMs; i += 100) { t += 100; c.update(t, ok, d, manual, manualOpen, S); }
}

int main() {
  { // idle: nothing happens
    GarageController c; uint32_t t = 0;
    tick(c, t, 3000, true, 150);
    assert(!c.gateOpen() && !c.carDetected() && !c.occupied());
  }
  { // car approaches -> opens immediately; leaves -> closes after 5 s
    GarageController c; uint32_t t = 0;
    tick(c, t, 1000, true, 150);
    tick(c, t, 100, true, 15);
    assert(c.carDetected() && c.approaching() && c.gateOpen() && !c.occupied());
    tick(c, t, 4000, true, 150);          // car gone for 4 s -> still open
    assert(c.gateOpen());
    tick(c, t, 1500, true, 150);          // > 5 s -> closed
    assert(!c.gateOpen() && !c.carDetected());
  }
  { // car parks: occupied after 3 s, barrier closes 5 s after approach ended
    GarageController c; uint32_t t = 0;
    tick(c, t, 500, true, 15);            // approaching
    assert(c.gateOpen());
    tick(c, t, 500, true, 5);             // very close, hold not elapsed
    assert(!c.occupied());
    tick(c, t, 3000, true, 5);
    assert(c.occupied() && c.carDetected());
    tick(c, t, 3000, true, 5);
    assert(!c.gateOpen() && c.occupied()); // closed behind the parked car
    tick(c, t, 500, true, 100);           // car leaves
    assert(!c.occupied());
  }
  { // hysteresis: 21 cm after being detected at 19 cm still counts as car
    GarageController c; uint32_t t = 0;
    tick(c, t, 100, true, 19);
    assert(c.carDetected());
    tick(c, t, 100, true, 21);
    assert(c.carDetected());
    tick(c, t, 100, true, 23);
    assert(!c.carDetected());
  }
  { // sensor fault never opens the gate and fail-safes closed
    GarageController c; uint32_t t = 0;
    tick(c, t, 500, true, 15);
    assert(c.gateOpen());
    tick(c, t, 6000, false, 0);
    assert(!c.gateOpen() && !c.carDetected());
    tick(c, t, 1000, false, 0);
    assert(!c.gateOpen());
  }
  { // manual mode follows the command regardless of the sensor
    GarageController c; uint32_t t = 0;
    tick(c, t, 500, true, 150, true, true);
    assert(c.gateOpen());
    tick(c, t, 500, true, 15, true, false);   // car present but manual says closed
    assert(!c.gateOpen());
  }
  { // custom thresholds from the app are honoured
    GarageController c; uint32_t t = 0;
    S.openThresholdCm = 40; S.autoCloseDelaySec = 1;
    tick(c, t, 100, true, 35);
    assert(c.gateOpen());
    tick(c, t, 1200, true, 150);
    assert(!c.gateOpen());
  }
  assert(garageLedPattern(false, false, false) == GarageLed::FAST_BLINK);
  assert(garageLedPattern(true, true, true) == GarageLed::SOLID);
  assert(garageLedPattern(true, false, true) == GarageLed::SLOW_BLINK);
  assert(garageLedPattern(true, false, false) == GarageLed::OFF);
  std::puts("garage_logic: all tests passed");
  return 0;
}
