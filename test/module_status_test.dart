import 'package:flutter_test/flutter_test.dart';
import 'package:smarthome_flutter/models/module_status.dart';
import 'package:smarthome_flutter/models/parse_utils.dart';

void main() {
  group('parse_utils', () {
    test('asBool understands bool, numbers and strings', () {
      expect(asBool(true), isTrue);
      expect(asBool(0), isFalse);
      expect(asBool(1), isTrue);
      expect(asBool('ON'), isTrue);
      expect(asBool('false'), isFalse);
      expect(asBool(null), isFalse);
      expect(asBool(null, fallback: true), isTrue);
    });

    test('asInt / asDouble are tolerant', () {
      expect(asInt(72.4), 72);
      expect(asInt('5'), 5);
      expect(asInt('abc'), isNull);
      expect(asDouble(3), 3.0);
      expect(asDouble('2.5'), 2.5);
      expect(asDouble(null), isNull);
    });

    test('asMap converts Map<Object?, Object?> and ignores non-maps', () {
      expect(asMap(<Object?, Object?>{'a': 1}), {'a': 1});
      expect(asMap('nope'), isEmpty);
      expect(asMap(null), isEmpty);
    });
  });

  group('ModuleStatus', () {
    test('parseLastSeen accepts seconds and milliseconds', () {
      expect(ModuleStatus.parseLastSeen(1765000000),
          DateTime.fromMillisecondsSinceEpoch(1765000000000));
      expect(ModuleStatus.parseLastSeen(1765000000000),
          DateTime.fromMillisecondsSinceEpoch(1765000000000));
      expect(ModuleStatus.parseLastSeen(0), isNull);
      expect(ModuleStatus.parseLastSeen(null), isNull);
    });

    test('fromMap reads heartbeat fields', () {
      final s = ModuleStatus.fromMap(<Object?, Object?>{
        'lastSeen': 1765000000000,
        'ip': '192.168.1.50',
        'rssi': -61,
        'uptimeSec': 120,
        'wifiReconnects': 2,
        'fw': '1.0',
      });
      expect(s.hasHeartbeat, isTrue);
      expect(s.ip, '192.168.1.50');
      expect(s.rssi, -61);
      expect(s.uptimeSec, 120);
      expect(s.wifiReconnects, 2);
      expect(s.firmware, '1.0');
    });

    test('empty map gives a status without heartbeat', () {
      final s = ModuleStatus.fromMap(null);
      expect(s.hasHeartbeat, isFalse);
      expect(s.wifiReconnects, 0);
    });
  });

  group('isModuleOnline', () {
    final now = DateTime(2026, 12, 2, 12, 0, 0);

    test('recent heartbeat is online', () {
      expect(isModuleOnline(now.subtract(const Duration(seconds: 10)), now: now),
          isTrue);
    });

    test('old heartbeat is offline', () {
      expect(isModuleOnline(now.subtract(const Duration(seconds: 30)), now: now),
          isFalse);
    });

    test('no heartbeat is offline', () {
      expect(isModuleOnline(null, now: now), isFalse);
    });

    test('small clock skew into the future still counts as online', () {
      expect(isModuleOnline(now.add(const Duration(seconds: 5)), now: now),
          isTrue);
    });
  });

  group('ModuleAlert', () {
    test('reads active flag and message', () {
      final a = ModuleAlert.fromMap(
          <Object?, Object?>{'active': true, 'message': 'Rain detected'});
      expect(a.active, isTrue);
      expect(a.message, 'Rain detected');
    });

    test('defaults to inactive', () {
      final a = ModuleAlert.fromMap(null);
      expect(a.active, isFalse);
      expect(a.message, '');
    });
  });
}
