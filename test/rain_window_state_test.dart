import 'package:flutter_test/flutter_test.dart';
import 'package:smarthome_flutter/models/rain_window_state.dart';

void main() {
  group('RainWindowState.fromSnapshotValue', () {
    test('returns null when the node does not exist', () {
      expect(RainWindowState.fromSnapshotValue(null), isNull);
      expect(RainWindowState.fromSnapshotValue(42), isNull);
    });

    test('empty node gives safe defaults', () {
      final s = RainWindowState.fromSnapshotValue(<Object?, Object?>{})!;
      expect(s.rainPercent, isNull);
      expect(s.isRaining, isFalse);
      expect(s.sensorOk, isTrue);
      expect(s.hasWindowState, isFalse);
      expect(s.manualMode, isFalse);
      expect(s.settings, const RainWindowSettings());
    });

    test('parses a full realistic snapshot', () {
      final s = RainWindowState.fromSnapshotValue(<Object?, Object?>{
        'sensors': <Object?, Object?>{
          'rainPercent': 72.4,
          'rainRaw': 2100,
          'isRaining': true,
          'sensorOk': true,
        },
        'status': <Object?, Object?>{
          'windowState': 'CLOSED',
          'closedByRain': true,
          'lastSeen': 1765000000000,
        },
        'commands': <Object?, Object?>{'mode': 'auto', 'roofClosed': true},
        'settings': <Object?, Object?>{
          'rainThresholdPercent': 40,
          'autoReopen': true,
          'reopenDelaySec': 60,
        },
        'alerts': <Object?, Object?>{'active': true, 'message': 'Rain'},
      })!;
      expect(s.rainPercent, 72); // rounded
      expect(s.rainRaw, 2100);
      expect(s.isRaining, isTrue);
      expect(s.windowClosed, isTrue);
      expect(s.closedByRain, isTrue);
      expect(s.manualMode, isFalse);
      expect(s.settings.rainThresholdPercent, 40);
      expect(s.settings.autoReopen, isTrue);
      expect(s.settings.reopenDelaySec, 60);
      expect(s.alert.active, isTrue);
    });

    test('manual mode and OPEN window are parsed', () {
      final s = RainWindowState.fromSnapshotValue(<Object?, Object?>{
        'commands': <Object?, Object?>{'mode': 'manual'},
        'status': <Object?, Object?>{'windowState': 'OPEN'},
      })!;
      expect(s.manualMode, isTrue);
      expect(s.windowClosed, isFalse);
      expect(s.hasWindowState, isTrue);
    });
  });

  group('RainWindowSettings', () {
    test('toMap uses the exact keys the ESP32 reads', () {
      expect(const RainWindowSettings().toMap().keys.toSet(),
          {'rainThresholdPercent', 'autoReopen', 'reopenDelaySec'});
    });

    test('toMap -> fromMap round trip', () {
      const original = RainWindowSettings(
          rainThresholdPercent: 55, autoReopen: true, reopenDelaySec: 120);
      expect(RainWindowSettings.fromMap(original.toMap()), original);
    });

    test('copyWith changes only the given field', () {
      final s = const RainWindowSettings().copyWith(autoReopen: true);
      expect(s.autoReopen, isTrue);
      expect(s.reopenDelaySec, const RainWindowSettings().reopenDelaySec);
    });
  });
}
