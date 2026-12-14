import 'module_status.dart';
import 'parse_utils.dart';

/// Everything the app knows about `devices/room_module`.
class RoomState {
  /// Same default as RoomModule.h on the ESP32.
  static const int defaultDarkThreshold = 2000;

  final int? lightLevel;
  final bool isDark;

  /// Actuator state reported by the ESP32.
  final bool ledOn;
  final bool curtainOpen;
  final bool hasActuatorState;

  /// `commands/mode`: "auto" or "manual".
  final bool manualMode;

  /// `settings/darkThreshold` (raw LDR value, 0-4095).
  final int darkThreshold;

  final ModuleStatus status;

  const RoomState({
    this.lightLevel,
    this.isDark = false,
    this.ledOn = false,
    this.curtainOpen = true,
    this.hasActuatorState = false,
    this.manualMode = false,
    this.darkThreshold = defaultDarkThreshold,
    this.status = const ModuleStatus(),
  });

  /// Returns null when the module node does not exist yet.
  static RoomState? fromSnapshotValue(Object? raw) {
    if (raw is! Map) return null;
    final m = asMap(raw);
    final sensors = asMap(m['sensors']);
    final status = asMap(m['status']);
    final commands = asMap(m['commands']);
    final settings = asMap(m['settings']);
    final curtainState = asString(status['curtainState']);
    return RoomState(
      lightLevel: asInt(sensors['lightLevel']),
      isDark: asBool(sensors['isDark']),
      ledOn: asBool(status['led']),
      curtainOpen: curtainState?.toUpperCase() != 'CLOSED',
      hasActuatorState: curtainState != null,
      manualMode: asString(commands['mode']) == 'manual',
      darkThreshold: asInt(settings['darkThreshold']) ?? defaultDarkThreshold,
      status: ModuleStatus.fromMap(m['status']),
    );
  }
}
