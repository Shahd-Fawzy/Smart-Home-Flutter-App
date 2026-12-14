import 'module_status.dart';
import 'parse_utils.dart';

/// Automation rules the ESP32 reads from `devices/rain_module/settings`.
class RainWindowSettings {
  static const int thresholdMin = 5, thresholdMax = 90;
  static const int reopenDelayMin = 5, reopenDelayMax = 300;

  final int rainThresholdPercent;
  final bool autoReopen;
  final int reopenDelaySec;

  const RainWindowSettings({
    // Same defaults as RainModule.h on the ESP32.
    this.rainThresholdPercent = 46,
    this.autoReopen = true,
    this.reopenDelaySec = 5,
  });

  factory RainWindowSettings.fromMap(Object? raw) {
    final m = asMap(raw);
    const d = RainWindowSettings();
    return RainWindowSettings(
      rainThresholdPercent:
          asInt(m['rainThresholdPercent']) ?? d.rainThresholdPercent,
      autoReopen: asBool(m['autoReopen'], fallback: d.autoReopen),
      reopenDelaySec: asInt(m['reopenDelaySec']) ?? d.reopenDelaySec,
    );
  }

  Map<String, Object> toMap() => {
        'rainThresholdPercent': rainThresholdPercent,
        'autoReopen': autoReopen,
        'reopenDelaySec': reopenDelaySec,
      };

  RainWindowSettings copyWith({
    int? rainThresholdPercent,
    bool? autoReopen,
    int? reopenDelaySec,
  }) =>
      RainWindowSettings(
        rainThresholdPercent: rainThresholdPercent ?? this.rainThresholdPercent,
        autoReopen: autoReopen ?? this.autoReopen,
        reopenDelaySec: reopenDelaySec ?? this.reopenDelaySec,
      );

  @override
  bool operator ==(Object other) =>
      other is RainWindowSettings &&
      other.rainThresholdPercent == rainThresholdPercent &&
      other.autoReopen == autoReopen &&
      other.reopenDelaySec == reopenDelaySec;

  @override
  int get hashCode =>
      Object.hash(rainThresholdPercent, autoReopen, reopenDelaySec);
}

/// Everything the app knows about `devices/rain_module`.
class RainWindowState {
  final int? rainPercent;
  final int? rainRaw;
  final bool isRaining;
  final bool sensorOk;

  /// Window position reported by the ESP32 ("CLOSED" / "OPEN").
  final bool windowClosed;
  final bool hasWindowState;
  final bool closedByRain;

  /// `commands/mode`: "auto" or "manual".
  final bool manualMode;

  final RainWindowSettings settings;
  final ModuleStatus status;
  final ModuleAlert alert;

  const RainWindowState({
    this.rainPercent,
    this.rainRaw,
    this.isRaining = false,
    this.sensorOk = true,
    this.windowClosed = false,
    this.hasWindowState = false,
    this.closedByRain = false,
    this.manualMode = false,
    this.settings = const RainWindowSettings(),
    this.status = const ModuleStatus(),
    this.alert = const ModuleAlert(),
  });

  /// Returns null when the module node does not exist yet.
  static RainWindowState? fromSnapshotValue(Object? raw) {
    if (raw is! Map) return null;
    final m = asMap(raw);
    final sensors = asMap(m['sensors']);
    final status = asMap(m['status']);
    final commands = asMap(m['commands']);
    final windowState = asString(status['windowState']);
    return RainWindowState(
      rainPercent: asInt(sensors['rainPercent']),
      rainRaw: asInt(sensors['rainRaw']),
      isRaining: asBool(sensors['isRaining']),
      sensorOk: asBool(sensors['sensorOk'], fallback: true),
      windowClosed: windowState?.toUpperCase() == 'CLOSED',
      hasWindowState: windowState != null,
      closedByRain: asBool(status['closedByRain']),
      manualMode: asString(commands['mode']) == 'manual',
      settings: RainWindowSettings.fromMap(m['settings']),
      status: ModuleStatus.fromMap(m['status']),
      alert: ModuleAlert.fromMap(m['alerts']),
    );
  }
}
