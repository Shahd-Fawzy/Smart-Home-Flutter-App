import 'module_status.dart';
import 'parse_utils.dart';

/// Automation thresholds the ESP32 reads from `devices/garage_module/settings`.
class GarageSettings {
  static const double openMin = 5, openMax = 100;
  static const double occupiedMin = 2, occupiedMax = 50;
  static const int closeDelayMin = 1, closeDelayMax = 60;
  static const int holdMin = 1, holdMax = 30;

  final double openThresholdCm;
  final double occupiedThresholdCm;
  final int autoCloseDelaySec;
  final int occupiedHoldSec;

  const GarageSettings({
    // Same defaults as GarageModule.h on the ESP32.
    this.openThresholdCm = 15,
    this.occupiedThresholdCm = 8,
    this.autoCloseDelaySec = 3,
    this.occupiedHoldSec = 3,
  });

  factory GarageSettings.fromMap(Object? raw) {
    final m = asMap(raw);
    const d = GarageSettings();
    return GarageSettings(
      openThresholdCm: asDouble(m['openThresholdCm']) ?? d.openThresholdCm,
      occupiedThresholdCm:
          asDouble(m['occupiedThresholdCm']) ?? d.occupiedThresholdCm,
      autoCloseDelaySec: asInt(m['autoCloseDelaySec']) ?? d.autoCloseDelaySec,
      occupiedHoldSec: asInt(m['occupiedHoldSec']) ?? d.occupiedHoldSec,
    );
  }

  Map<String, Object> toMap() => {
        'openThresholdCm': openThresholdCm,
        'occupiedThresholdCm': occupiedThresholdCm,
        'autoCloseDelaySec': autoCloseDelaySec,
        'occupiedHoldSec': occupiedHoldSec,
      };

  GarageSettings copyWith({
    double? openThresholdCm,
    double? occupiedThresholdCm,
    int? autoCloseDelaySec,
    int? occupiedHoldSec,
  }) =>
      GarageSettings(
        openThresholdCm: openThresholdCm ?? this.openThresholdCm,
        occupiedThresholdCm: occupiedThresholdCm ?? this.occupiedThresholdCm,
        autoCloseDelaySec: autoCloseDelaySec ?? this.autoCloseDelaySec,
        occupiedHoldSec: occupiedHoldSec ?? this.occupiedHoldSec,
      );

  @override
  bool operator ==(Object other) =>
      other is GarageSettings &&
      other.openThresholdCm == openThresholdCm &&
      other.occupiedThresholdCm == occupiedThresholdCm &&
      other.autoCloseDelaySec == autoCloseDelaySec &&
      other.occupiedHoldSec == occupiedHoldSec;

  @override
  int get hashCode => Object.hash(openThresholdCm, occupiedThresholdCm,
      autoCloseDelaySec, occupiedHoldSec);
}

/// Everything the app knows about `devices/garage_module`.
class GarageState {
  final double? distanceCm;
  final bool carDetected;
  final bool occupied;
  final bool sensorOk;

  /// Barrier position reported by the ESP32 ("OPEN" / "CLOSED").
  final bool gateOpen;
  final bool hasGateState;

  /// `commands/mode`: "auto" or "manual".
  final bool manualMode;

  final GarageSettings settings;
  final ModuleStatus status;
  final ModuleAlert alert;

  const GarageState({
    this.distanceCm,
    this.carDetected = false,
    this.occupied = false,
    this.sensorOk = true,
    this.gateOpen = false,
    this.hasGateState = false,
    this.manualMode = false,
    this.settings = const GarageSettings(),
    this.status = const ModuleStatus(),
    this.alert = const ModuleAlert(),
  });

  /// Returns null when the module node does not exist yet.
  static GarageState? fromSnapshotValue(Object? raw) {
    if (raw is! Map) return null;
    final m = asMap(raw);
    final sensors = asMap(m['sensors']);
    final status = asMap(m['status']);
    final commands = asMap(m['commands']);
    final gateState = asString(status['gateState']);
    return GarageState(
      distanceCm: asDouble(sensors['distanceCm']),
      carDetected: asBool(sensors['carDetected']),
      occupied: asBool(sensors['occupied']),
      sensorOk: asBool(sensors['sensorOk'], fallback: true),
      gateOpen: gateState?.toUpperCase() == 'OPEN',
      hasGateState: gateState != null,
      manualMode: asString(commands['mode']) == 'manual',
      settings: GarageSettings.fromMap(m['settings']),
      status: ModuleStatus.fromMap(m['status']),
      alert: ModuleAlert.fromMap(m['alerts']),
    );
  }
}
