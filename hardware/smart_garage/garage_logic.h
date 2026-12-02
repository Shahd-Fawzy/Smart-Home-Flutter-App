/**
 * garage_logic.h  --  Smart Garage decision logic (hardware independent)
 *
 * Pure C++ (no Arduino calls) so it can be unit-tested on a PC:
 *   g++ -std=c++17 hardware/tests/test_garage_logic.cpp -o /tmp/t && /tmp/t
 *
 * Geometry assumed (sensor mounted at the BACK wall of the model garage,
 * looking towards the entrance):
 *
 *      entrance  <-------------------------------  sensor
 *                 far      approach zone      parked zone
 *                         d <= openThreshold   d <= occupiedThreshold
 *
 *  - Approach zone  (occupied < d <= open): car is arriving  -> open barrier
 *  - Parked zone    (d <= occupied, held occupiedHoldSec) : garage OCCUPIED
 *  - Barrier closes autoCloseDelaySec after the car stopped "approaching"
 *    (i.e. it parked, or it left).
 */
#pragma once
#include <stdint.h>

struct GarageSettings {
  float    openThresholdCm     = 20.0f;  // car closer than this -> open
  float    occupiedThresholdCm = 8.0f;   // car closer than this -> parked
  uint16_t autoCloseDelaySec   = 5;      // close barrier this long after approach ends
  uint16_t occupiedHoldSec     = 3;      // must stay parked this long to count as occupied
};

class GarageController {
 public:
  static constexpr float HYSTERESIS_CM = 2.0f;  // avoids flicker at the thresholds

  /**
   * @param nowMs        current millis()
   * @param sensorOk     false when the ultrasonic sensor is not responding
   * @param distanceCm   latest filtered distance (ignored when !sensorOk)
   * @param manualMode   true = obey manualOpen, false = automatic
   * @param manualOpen   barrier command from the app (commands/gateOpen)
   */
  void update(uint32_t nowMs, bool sensorOk, float distanceCm, bool manualMode,
              bool manualOpen, const GarageSettings& s) {
    if (sensorOk) {
      // --- presence (with hysteresis) ---
      const float openLimit = _car ? s.openThresholdCm + HYSTERESIS_CM : s.openThresholdCm;
      _car = (distanceCm > 0.0f) && (distanceCm <= openLimit);

      // --- parked / occupied (debounced) ---
      const float nearLimit = _near ? s.occupiedThresholdCm + HYSTERESIS_CM : s.occupiedThresholdCm;
      const bool nearNow = (distanceCm > 0.0f) && (distanceCm <= nearLimit);
      if (nearNow && !_near) _nearSinceMs = nowMs;
      _near = nearNow;
      if (_near) {
        if (nowMs - _nearSinceMs >= (uint32_t)s.occupiedHoldSec * 1000UL) _occupied = true;
      } else {
        _occupied = false;
      }
      _approaching = _car && !_near;
    } else {
      // Sensor fault: keep last occupancy, but never trigger an automatic opening.
      _car = false;
      _near = false;
      _approaching = false;
    }

    if (manualMode) {
      _gateOpen = manualOpen;
    } else if (_approaching) {
      _gateOpen = true;
      _lastApproachMs = nowMs;
      _haveApproach = true;
    } else if (_gateOpen &&
               (!_haveApproach || nowMs - _lastApproachMs >= (uint32_t)s.autoCloseDelaySec * 1000UL)) {
      _gateOpen = false;  // also the fail-safe when the sensor is dead
    }
  }

  bool carDetected() const { return _car; }
  bool approaching() const { return _approaching; }
  bool occupied() const { return _occupied; }
  bool gateOpen() const { return _gateOpen; }

 private:
  bool _car = false, _near = false, _approaching = false, _occupied = false, _gateOpen = false;
  bool _haveApproach = false;
  uint32_t _lastApproachMs = 0, _nearSinceMs = 0;
};

/** LED indicator pattern derived from the controller state. */
enum class GarageLed : uint8_t { OFF, SOLID, SLOW_BLINK, FAST_BLINK };

inline GarageLed garageLedPattern(bool sensorOk, bool occupied, bool gateOpen) {
  if (!sensorOk) return GarageLed::FAST_BLINK;  // fault
  if (occupied) return GarageLed::SOLID;        // garage occupied
  if (gateOpen) return GarageLed::SLOW_BLINK;   // barrier open / car arriving
  return GarageLed::OFF;                        // free & closed
}
