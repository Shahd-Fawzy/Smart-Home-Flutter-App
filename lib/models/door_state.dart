import 'module_status.dart';
import 'parse_utils.dart';

/// Everything the app knows about `devices/door_module`.
class DoorState {
  /// Same defaults as DoorModule.h on the ESP32.
  static const bool defaultAutoLock = true;
  static const int defaultAutoLockSec = 3;

  final String? lastCardUid;

  /// "granted", "denied" or "none".
  final String lastAccess;

  /// Door position reported by the ESP32 (`status/lockState`).
  final bool doorOpen;
  final bool hasLockState;

  /// `settings/autoLock` and `settings/autoLockSec`.
  final bool autoLock;
  final int autoLockSec;

  final ModuleStatus status;
  final ModuleAlert alert;

  const DoorState({
    this.lastCardUid,
    this.lastAccess = 'none',
    this.doorOpen = false,
    this.hasLockState = false,
    this.autoLock = defaultAutoLock,
    this.autoLockSec = defaultAutoLockSec,
    this.status = const ModuleStatus(),
    this.alert = const ModuleAlert(),
  });

  /// Returns null when the module node does not exist yet.
  static DoorState? fromSnapshotValue(Object? raw) {
    if (raw is! Map) return null;
    final m = asMap(raw);
    final sensors = asMap(m['sensors']);
    final status = asMap(m['status']);
    final settings = asMap(m['settings']);
    final lockState = asString(status['lockState']);
    final uid = asString(sensors['lastCardUid']);
    return DoorState(
      lastCardUid: (uid == null || uid.isEmpty) ? null : uid,
      lastAccess: asString(sensors['lastAccess']) ?? 'none',
      doorOpen: lockState?.toUpperCase() == 'OPEN',
      hasLockState: lockState != null,
      autoLock: asBool(settings['autoLock'], fallback: defaultAutoLock),
      autoLockSec: asInt(settings['autoLockSec']) ?? defaultAutoLockSec,
      status: ModuleStatus.fromMap(m['status']),
      alert: ModuleAlert.fromMap(m['alerts']),
    );
  }
}
