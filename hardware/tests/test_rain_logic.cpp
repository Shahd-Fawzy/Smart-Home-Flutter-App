// Host-side unit tests for rain_logic.h  (no ESP32 needed)
//   g++ -std=c++17 -Wall hardware/tests/test_rain_logic.cpp -o /tmp/test_rain && /tmp/test_rain
#include <cassert>
#include <cmath>
#include <cstdio>
#include "../smart_rain_window/rain_logic.h"

static RainSettings S;  // defaults: threshold 30 %, no auto re-open, 30 s delay

static void tick(RainController& c, uint32_t& t, uint32_t dtMs, bool ok, float wet,
                 bool manual = false, bool manualClosed = false) {
  for (uint32_t i = 0; i < dtMs; i += 100) { t += 100; c.update(t, ok, wet, manual, manualClosed, S); }
}

int main() {
  { // calibration maths
    assert(rainWetnessPercent(4095, 4095, 1200) == 0.0f);
    assert(rainWetnessPercent(1200, 4095, 1200) == 100.0f);
    assert(rainWetnessPercent(0, 4095, 1200) == 100.0f);      // clamped
    assert(rainWetnessPercent(4095, 4095, 1200) >= 0.0f);
    assert(std::fabs(rainWetnessPercent(2647, 4095, 1200) - 50.0f) < 0.1f);
  }
  { // dry: nothing happens
    RainController c; uint32_t t = 0;
    tick(c, t, 5000, true, 2);
    assert(!c.raining() && !c.windowClosed());
  }
  { // a 1 s splash is ignored (2 s debounce)
    RainController c; uint32_t t = 0;
    tick(c, t, 1000, true, 80);
    assert(!c.raining() && !c.windowClosed());
    tick(c, t, 1000, true, 0);
    tick(c, t, 3000, true, 0);
    assert(!c.raining());
  }
  { // sustained rain -> window closes automatically
    RainController c; uint32_t t = 0;
    tick(c, t, 2500, true, 60);
    assert(c.raining() && c.windowClosed() && c.closedByRain());
  }
  { // rain stops, autoReopen OFF -> stays closed
    RainController c; uint32_t t = 0;
    tick(c, t, 2500, true, 60);
    tick(c, t, 60000, true, 0);
    assert(!c.raining() && c.windowClosed());
  }
  { // rain stops, autoReopen ON -> re-opens after delay
    RainController c; uint32_t t = 0;
    S.autoReopen = true; S.reopenDelaySec = 10;
    tick(c, t, 2500, true, 60);
    tick(c, t, 3000, true, 0);               // debounce passes, dry timer starts
    assert(!c.raining() && c.windowClosed());
    tick(c, t, 9000, true, 0);
    assert(c.windowClosed());
    tick(c, t, 3000, true, 0);
    assert(!c.windowClosed() && !c.closedByRain());
    S.autoReopen = false;
  }
  { // hysteresis: 27 % (below 30 but above 25) does NOT clear the rain state
    RainController c; uint32_t t = 0;
    tick(c, t, 2500, true, 60);
    tick(c, t, 5000, true, 27);
    assert(c.raining());
    tick(c, t, 2500, true, 20);
    assert(!c.raining());
  }
  { // manual mode follows the command; rain does not override the user
    RainController c; uint32_t t = 0;
    tick(c, t, 3000, true, 80, true, false);
    assert(c.raining() && !c.windowClosed());
    tick(c, t, 500, true, 80, true, true);
    assert(c.windowClosed() && !c.closedByRain());
  }
  { // threshold from the app is honoured
    RainController c; uint32_t t = 0;
    S.rainThresholdPercent = 70;
    tick(c, t, 3000, true, 60);
    assert(!c.raining());
    tick(c, t, 3000, true, 75);
    assert(c.raining() && c.windowClosed());
    S.rainThresholdPercent = 30;
  }
  { // sensor fault keeps the last state
    RainController c; uint32_t t = 0;
    tick(c, t, 2500, true, 60);
    tick(c, t, 5000, false, 0);
    assert(c.raining() && c.windowClosed());
  }
  std::puts("rain_logic: all tests passed");
  return 0;
}
