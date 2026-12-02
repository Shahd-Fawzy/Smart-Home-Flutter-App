/**
 * rain_logic.h  --  Smart Rain & Window decision logic (hardware independent)
 *
 * Pure C++ so it can be unit-tested on a PC:
 *   g++ -std=c++17 hardware/tests/test_rain_logic.cpp -o /tmp/t && /tmp/t
 *
 *  - "wetness" is 0..100 %  (0 = bone dry, 100 = soaked), computed in the
 *    firmware from the raw ADC value and the dry/wet calibration constants.
 *  - Rain is declared only after the wetness stays above the threshold for
 *    CONFIRM_MS (debounce against a single splash / electrical noise) and is
 *    cleared after it stays below (threshold - HYSTERESIS_PCT) for CONFIRM_MS.
 *  - AUTO mode : rain  -> window is closed automatically.
 *                dry   -> window re-opens only if autoReopen is enabled, the
 *                         window was closed BY RAIN, and it has stayed dry for
 *                         reopenDelaySec.
 *  - MANUAL mode: window simply follows the app command (commands/roofClosed).
 */
#pragma once
#include <stdint.h>

struct RainSettings {
  uint8_t  rainThresholdPercent = 30;     // wetness >= this -> raining
  bool     autoReopen           = false;  // re-open window when rain stops
  uint16_t reopenDelaySec       = 30;     // dry time required before re-opening
};

class RainController {
 public:
  static constexpr float    HYSTERESIS_PCT = 5.0f;
  static constexpr uint32_t CONFIRM_MS     = 2000;

  void update(uint32_t nowMs, bool sensorOk, float wetnessPct, bool manualMode,
              bool manualClosed, const RainSettings& s) {
    if (sensorOk) {
      const bool above = wetnessPct >= (float)s.rainThresholdPercent;
      const bool below = wetnessPct < ((float)s.rainThresholdPercent - HYSTERESIS_PCT);
      const bool wantChange = _raining ? below : above;
      if (wantChange) {
        if (!_pending) { _pending = true; _pendingSinceMs = nowMs; }
        if (nowMs - _pendingSinceMs >= CONFIRM_MS) {
          _raining = !_raining;
          _pending = false;
          if (!_raining) _dryStartMs = nowMs;
        }
      } else {
        _pending = false;
      }
    }
    // (sensor fault: keep last rain state, never invent a new one)

    if (manualMode) {
      _closed = manualClosed;
      _closedByRain = false;
    } else if (_raining) {
      if (!_closed) _closedByRain = true;
      _closed = true;
    } else if (_closed && _closedByRain && s.autoReopen &&
               nowMs - _dryStartMs >= (uint32_t)s.reopenDelaySec * 1000UL) {
      _closed = false;
      _closedByRain = false;
    }
  }

  bool raining() const { return _raining; }
  bool windowClosed() const { return _closed; }
  bool closedByRain() const { return _closedByRain; }

 private:
  bool _raining = false, _pending = false, _closed = false, _closedByRain = false;
  uint32_t _pendingSinceMs = 0, _dryStartMs = 0;
};

/** Converts a raw 12-bit ADC value into 0..100 % wetness. dryRaw > wetRaw. */
inline float rainWetnessPercent(int raw, int dryRaw, int wetRaw) {
  if (dryRaw == wetRaw) return 0.0f;
  float p = (float)(dryRaw - raw) * 100.0f / (float)(dryRaw - wetRaw);
  if (p < 0.0f) p = 0.0f;
  if (p > 100.0f) p = 100.0f;
  return p;
}
