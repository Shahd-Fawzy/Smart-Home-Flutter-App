import 'parse_utils.dart';

/// Heartbeat information every ESP32 module publishes under `<module>/status`.
class ModuleStatus {
  /// How long without a heartbeat before a module is shown as offline.
  /// The firmware publishes at least every 2 s; 20 s tolerates WiFi hiccups.
  static const Duration offlineAfter = Duration(seconds: 20);

  final DateTime? lastSeen;
  final String? ip;
  final int? rssi;
  final int? uptimeSec;
  final int wifiReconnects;
  final String? firmware;

  const ModuleStatus({
    this.lastSeen,
    this.ip,
    this.rssi,
    this.uptimeSec,
    this.wifiReconnects = 0,
    this.firmware,
  });

  factory ModuleStatus.fromMap(Object? raw) {
    final m = asMap(raw);
    return ModuleStatus(
      lastSeen: parseLastSeen(m['lastSeen']),
      ip: asString(m['ip']),
      rssi: asInt(m['rssi']),
      uptimeSec: asInt(m['uptimeSec']),
      wifiReconnects: asInt(m['wifiReconnects']) ?? 0,
      firmware: asString(m['fw']),
    );
  }

  /// Accepts epoch milliseconds (Firebase server timestamp) or epoch seconds.
  static DateTime? parseLastSeen(Object? value) {
    final v = asInt(value);
    if (v == null || v <= 0) return null;
    final ms = v < 100000000000 ? v * 1000 : v;
    return DateTime.fromMillisecondsSinceEpoch(ms);
  }

  bool get hasHeartbeat => lastSeen != null;
}

/// True while [lastSeen] is recent enough for the module to count as online.
bool isModuleOnline(DateTime? lastSeen, {DateTime? now}) {
  if (lastSeen == null) return false;
  final reference = now ?? DateTime.now();
  return reference.difference(lastSeen).abs() <= ModuleStatus.offlineAfter;
}

/// Critical-event flag published under `<module>/alerts`.
class ModuleAlert {
  final bool active;
  final String message;

  const ModuleAlert({this.active = false, this.message = ''});

  factory ModuleAlert.fromMap(Object? raw) {
    final m = asMap(raw);
    return ModuleAlert(
      active: asBool(m['active']),
      message: asString(m['message']) ?? '',
    );
  }
}
