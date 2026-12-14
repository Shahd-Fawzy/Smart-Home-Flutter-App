import 'dart:math' as math;

import 'package:material_ui/material_ui.dart';

import '../models/garage_state.dart';
import '../services/garage_service.dart';
import '../widgets/alert_banner.dart';
import '../widgets/command_feedback.dart';
import '../widgets/connection_banner.dart';
import '../widgets/info_tile.dart';
import '../widgets/module_stream_builder.dart';
import '../widgets/online_indicator.dart';
import '../widgets/setting_slider.dart';

/// Detail + control screen for the Smart Garage module:
/// live status, barrier control, automation settings, device info.
class GarageScreen extends StatefulWidget {
  const GarageScreen({super.key});

  @override
  State<GarageScreen> createState() => _GarageScreenState();
}

class _GarageScreenState extends State<GarageScreen> {
  final GarageService _service = GarageService();

  /// Unsaved slider edits. null = nothing edited, show what Firebase has.
  GarageSettings? _draft;

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(
        title: const Text('Smart Garage'),
        backgroundColor: Colors.indigo,
        foregroundColor: Colors.white,
      ),
      body: Column(
        children: [
          const Padding(
            padding: EdgeInsets.fromLTRB(16, 12, 16, 0),
            child: ConnectionBanner(),
          ),
          Expanded(
            child: ModuleStreamBuilder<GarageState>(
              streamFactory: _service.watch,
              emptyMessage:
                  'No data from the garage module yet.\nIs the ESP32 powered on and connected to WiFi?',
              builder: _buildBody,
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildBody(BuildContext context, GarageState s) {
    return LastSeenBuilder(
      lastSeen: s.status.lastSeen,
      builder: (context, online) {
        return ListView(
          padding: const EdgeInsets.all(16),
          children: [
            _statusSection(context, s, online),
            const SizedBox(height: 12),
            _controlSection(context, s, online),
            const SizedBox(height: 12),
            _settingsSection(context, s),
            const SizedBox(height: 12),
            _deviceInfoSection(context, s, online),
          ],
        );
      },
    );
  }

  // ---------------------------------------------------------------- status
  Widget _statusSection(BuildContext context, GarageState s, bool online) {
    final proximity = s.distanceCm == null
        ? 0.0
        : (1 - (s.distanceCm! / 100)).clamp(0.0, 1.0).toDouble();
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              children: [
                const Expanded(
                  child: Text(
                    'Live status',
                    style: TextStyle(fontSize: 18, fontWeight: FontWeight.bold),
                  ),
                ),
                OnlinePill(online: online),
              ],
            ),
            const SizedBox(height: 12),
            if (!online)
              AlertBanner(
                critical: false,
                icon: Icons.portable_wifi_off_rounded,
                message: s.status.hasHeartbeat
                    ? 'Module offline - last seen ${describeLastSeen(s.status.lastSeen)}. Controls are disabled.'
                    : 'Module has never reported. Controls are disabled.',
              )
            else if (s.alert.active)
              AlertBanner(message: s.alert.message),
            Wrap(
              spacing: 8,
              runSpacing: 8,
              children: [
                InfoTile(
                  icon: Icons.straighten,
                  label: 'Distance',
                  value: s.distanceCm == null
                      ? '-- cm'
                      : '${s.distanceCm!.toStringAsFixed(1)} cm',
                ),
                InfoTile(
                  icon: Icons.directions_car,
                  label: 'Car',
                  value: s.carDetected ? 'Detected' : 'None',
                  color: s.carDetected ? Colors.orange.shade800 : null,
                ),
                InfoTile(
                  icon: Icons.local_parking,
                  label: 'Garage',
                  value: s.occupied ? 'Occupied' : 'Free',
                  color: s.occupied ? Colors.red.shade700 : Colors.green.shade700,
                ),
                InfoTile(
                  icon: s.gateOpen ? Icons.lock_open : Icons.lock,
                  label: 'Barrier',
                  value: s.hasGateState ? (s.gateOpen ? 'OPEN' : 'CLOSED') : '--',
                ),
                InfoTile(
                  icon: s.sensorOk ? Icons.sensors : Icons.sensors_off,
                  label: 'Sensor',
                  value: s.sensorOk ? 'OK' : 'FAULT',
                  color: s.sensorOk ? Colors.green.shade700 : Colors.red.shade700,
                ),
              ],
            ),
            const SizedBox(height: 16),
            Text('Proximity to sensor',
                style: Theme.of(context).textTheme.bodySmall),
            const SizedBox(height: 4),
            LinearProgressIndicator(
              value: proximity,
              minHeight: 10,
              borderRadius: BorderRadius.circular(6),
            ),
          ],
        ),
      ),
    );
  }

  // --------------------------------------------------------------- control
  Widget _controlSection(BuildContext context, GarageState s, bool online) {
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            const Text(
              'Barrier control',
              style: TextStyle(fontSize: 18, fontWeight: FontWeight.bold),
            ),
            const SizedBox(height: 12),
            SegmentedButton<bool>(
              segments: const [
                ButtonSegment<bool>(
                  value: true,
                  icon: Icon(Icons.auto_mode),
                  label: Text('Auto'),
                ),
                ButtonSegment<bool>(
                  value: false,
                  icon: Icon(Icons.touch_app),
                  label: Text('Manual'),
                ),
              ],
              selected: {!s.manualMode},
              onSelectionChanged: online
                  ? (selection) => sendCommand(
                        context,
                        () => _service.setAutoMode(
                          selection.first,
                          currentlyOpen: s.gateOpen,
                        ),
                      )
                  : null,
            ),
            const SizedBox(height: 8),
            Text(
              s.manualMode
                  ? 'Manual: the barrier only moves when you press the button.'
                  : 'Auto: the barrier opens when a car approaches and closes by itself.',
              style: Theme.of(context).textTheme.bodySmall,
            ),
            const SizedBox(height: 12),
            SizedBox(
              width: double.infinity,
              height: 48,
              child: FilledButton.icon(
                onPressed: online
                    ? () => sendCommand(
                          context,
                          () => _service.setGateManually(!s.gateOpen),
                        )
                    : null,
                icon: Icon(s.gateOpen ? Icons.lock : Icons.lock_open),
                label: Text(s.gateOpen ? 'Close barrier' : 'Open barrier'),
              ),
            ),
            if (!s.manualMode)
              Padding(
                padding: const EdgeInsets.only(top: 6),
                child: Text(
                  'Pressing the button switches to manual mode.',
                  style: Theme.of(context).textTheme.bodySmall,
                ),
              ),
          ],
        ),
      ),
    );
  }

  // -------------------------------------------------------------- settings
  Widget _settingsSection(BuildContext context, GarageState s) {
    final shown = _draft ?? s.settings;
    final dirty = _draft != null && _draft != s.settings;

    return Card(
      child: Padding(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            const Text(
              'Automation settings',
              style: TextStyle(fontSize: 18, fontWeight: FontWeight.bold),
            ),
            const SizedBox(height: 4),
            Text(
              'The garage ESP32 reads these values from Firebase every few seconds.',
              style: Theme.of(context).textTheme.bodySmall,
            ),
            const SizedBox(height: 12),
            SettingSlider(
              label: 'Open barrier when car is closer than',
              valueText: '${shown.openThresholdCm.round()} cm',
              value: shown.openThresholdCm,
              min: GarageSettings.openMin,
              max: GarageSettings.openMax,
              divisions: (GarageSettings.openMax - GarageSettings.openMin).round(),
              onChanged: (v) => setState(() {
                final open = v.roundToDouble();
                final occupied = math.min(shown.occupiedThresholdCm, open - 1);
                _draft = shown.copyWith(
                  openThresholdCm: open,
                  occupiedThresholdCm: math.max(GarageSettings.occupiedMin, occupied),
                );
              }),
            ),
            SettingSlider(
              label: 'Garage counts as occupied below',
              valueText: '${shown.occupiedThresholdCm.round()} cm',
              value: shown.occupiedThresholdCm,
              min: GarageSettings.occupiedMin,
              max: GarageSettings.occupiedMax,
              divisions:
                  (GarageSettings.occupiedMax - GarageSettings.occupiedMin).round(),
              helper: 'Must be smaller than the opening distance.',
              onChanged: (v) => setState(() {
                final occupied = math.min(v.roundToDouble(), shown.openThresholdCm - 1);
                _draft = shown.copyWith(
                  occupiedThresholdCm: math.max(GarageSettings.occupiedMin, occupied),
                );
              }),
            ),
            SettingSlider(
              label: 'Auto-close delay',
              valueText: '${shown.autoCloseDelaySec} s',
              value: shown.autoCloseDelaySec.toDouble(),
              min: GarageSettings.closeDelayMin.toDouble(),
              max: GarageSettings.closeDelayMax.toDouble(),
              divisions: GarageSettings.closeDelayMax - GarageSettings.closeDelayMin,
              onChanged: (v) => setState(() {
                _draft = shown.copyWith(autoCloseDelaySec: v.round());
              }),
            ),
            SettingSlider(
              label: 'Parked time before "occupied"',
              valueText: '${shown.occupiedHoldSec} s',
              value: shown.occupiedHoldSec.toDouble(),
              min: GarageSettings.holdMin.toDouble(),
              max: GarageSettings.holdMax.toDouble(),
              divisions: GarageSettings.holdMax - GarageSettings.holdMin,
              helper: 'How long the car must stay very close to count as parked.',
              onChanged: (v) => setState(() {
                _draft = shown.copyWith(occupiedHoldSec: v.round());
              }),
            ),
            Row(
              children: [
                FilledButton.icon(
                  onPressed: dirty ? () => _save(context) : null,
                  icon: const Icon(Icons.save),
                  label: const Text('Save to device'),
                ),
                const SizedBox(width: 8),
                TextButton(
                  onPressed: dirty ? () => setState(() => _draft = null) : null,
                  child: const Text('Discard'),
                ),
              ],
            ),
          ],
        ),
      ),
    );
  }

  Future<void> _save(BuildContext context) async {
    final draft = _draft;
    if (draft == null) return;
    final ok = await sendCommand(
      context,
      () => _service.saveSettings(draft),
      successMessage: 'Settings saved - the garage module will apply them shortly.',
    );
    if (ok && mounted) setState(() => _draft = null);
  }

  // ----------------------------------------------------------- device info
  Widget _deviceInfoSection(BuildContext context, GarageState s, bool online) {
    final st = s.status;
    final style = Theme.of(context).textTheme.bodyMedium;
    String row(String k, Object? v) => '$k: ${v ?? '-'}';
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            const Text(
              'Device info',
              style: TextStyle(fontSize: 18, fontWeight: FontWeight.bold),
            ),
            const SizedBox(height: 8),
            Text(row('Last seen', describeLastSeen(st.lastSeen)), style: style),
            Text(row('IP address', st.ip), style: style),
            Text(row('WiFi signal', st.rssi == null ? null : '${st.rssi} dBm'),
                style: style),
            Text(row('Uptime', st.uptimeSec == null ? null : '${st.uptimeSec} s'),
                style: style),
            Text(row('WiFi reconnects', st.wifiReconnects), style: style),
            Text(row('Firmware', st.firmware), style: style),
          ],
        ),
      ),
    );
  }
}
