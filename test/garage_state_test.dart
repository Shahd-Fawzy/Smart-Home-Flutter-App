import 'package:flutter_test/flutter_test.dart';
import 'package:smarthome_flutter/models/garage_state.dart';

void main() {
  group('GarageState.fromSnapshotValue', () {
    test('returns null when the node does not exist', () {
      expect(GarageState.fromSnapshotValue(null), isNull);
      expect(GarageState.fromSnapshotValue('x'), isNull);
    });

    test('empty node gives safe defaults', () {
      final s = GarageState.fromSnapshotValue(<Object?, Object?>{})!;
      expect(s.distanceCm, isNull);
      expect(s.carDetected, isFalse);
      expect(s.occupied, isFalse);
      expect(s.sensorOk, isTrue);
      expect(s.hasGateState, isFalse);
      expect(s.manualMode, isFalse);
      expect(s.settings, const GarageSettings());
      expect(s.status.hasHeartbeat, isFalse);
    });

    test('parses a full realistic snapshot', () {
      final s = GarageState.fromSnapshotValue(<Object?, Object?>{
        'sensors': <Object?, Object?>{
          'distanceCm': 14, // RTDB may return int for a double
          'carDetected': true,
          'occupied': false,
          'sensorOk': true,
        },
        'status': <Object?, Object?>{
          'gateState': 'OPEN',
          'lastSeen': 1765000000000,
        },
        'commands': <Object?, Object?>{'mode': 'manual', 'gateOpen': true},
        'settings': <Object?, Object?>{
          'openThresholdCm': 30,
          'occupiedThresholdCm': 10,
          'autoCloseDelaySec': 8,
          'occupiedHoldSec': 4,
        },
        'alerts': <Object?, Object?>{'active': true, 'message': 'Car'},
      })!;
      expect(s.distanceCm, 14.0);
      expect(s.carDetected, isTrue);
      expect(s.gateOpen, isTrue);
      expect(s.hasGateState, isTrue);
      expect(s.manualMode, isTrue);
      expect(s.settings.openThresholdCm, 30.0);
      expect(s.settings.occupiedThresholdCm, 10.0);
      expect(s.settings.autoCloseDelaySec, 8);
      expect(s.settings.occupiedHoldSec, 4);
      expect(s.alert.active, isTrue);
      expect(s.status.hasHeartbeat, isTrue);
    });

    test('gate state is case-insensitive and CLOSED means not open', () {
      final closed = GarageState.fromSnapshotValue(<Object?, Object?>{
        'status': <Object?, Object?>{'gateState': 'closed'}
      })!;
      expect(closed.gateOpen, isFalse);
      expect(closed.hasGateState, isTrue);
    });

    test('sensorOk=false is reported', () {
      final s = GarageState.fromSnapshotValue(<Object?, Object?>{
        'sensors': <Object?, Object?>{'sensorOk': false}
      })!;
      expect(s.sensorOk, isFalse);
    });
  });

  group('GarageSettings', () {
    test('toMap uses the exact keys the ESP32 reads', () {
      expect(const GarageSettings().toMap().keys.toSet(), {
        'openThresholdCm',
        'occupiedThresholdCm',
        'autoCloseDelaySec',
        'occupiedHoldSec',
      });
    });

    test('toMap -> fromMap round trip', () {
      const original = GarageSettings(
          openThresholdCm: 35,
          occupiedThresholdCm: 12,
          autoCloseDelaySec: 9,
          occupiedHoldSec: 6);
      expect(GarageSettings.fromMap(original.toMap()), original);
    });

    test('copyWith changes only the given field', () {
      final s = const GarageSettings().copyWith(autoCloseDelaySec: 15);
      expect(s.autoCloseDelaySec, 15);
      expect(s.openThresholdCm, const GarageSettings().openThresholdCm);
    });
  });
}
