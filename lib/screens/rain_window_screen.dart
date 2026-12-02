import 'package:flutter/material.dart';

import '../models/rain_window_state.dart';
import '../services/rain_window_service.dart';
import '../widgets/alert_banner.dart';
import '../widgets/command_feedback.dart';
import '../widgets/connection_banner.dart';
import '../widgets/info_tile.dart';
import '../widgets/module_stream_builder.dart';
import '../widgets/online_indicator.dart';
import '../widgets/setting_slider.dart';

/// Detail + control screen for the Smart Rain & Window module:
/// live status, window control, automation rules, device info.
class RainWindowScreen extends StatefulWidget {
  const RainWindowScreen({super.key});

  @override
  State<RainWindowScreen> createState() => _RainWindowScreenState();
}

class _RainWindowScreenState extends State<RainWindowScreen> {
  final RainWindowService _service = RainWindowService();

  /// Unsaved edits. null = nothing edited, show what Firebase has.
  RainWindowSettings? _draft;

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(
        title: const Text('Rain & Window'),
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
            child: ModuleStreamBuilder<RainWindowState>(
              streamFactory: _service.watch,
              emptyMessage:
                  'No data from the rain module yet.\nIs the ESP32 powered on and connected to WiFi?',
              builder: _buildBody,
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildBody(BuildContext context, RainWindowState s) {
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
            _deviceInfoSection(context, s),
          ],
        );
      },
    );
  }

  // ---------------------------------------------------------------- status
  Widget _statusSection(BuildContext context, RainWindowState s, bool online) {
    final wetness = ((s.rainPercent ?? 0) / 100).clamp(0.0, 1.0).toDouble();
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
                  icon: s.isRaining ? Icons.thunderstorm : Icons.wb_sunny,
                  label: 'Weather',
                  value: s.isRaining ? 'RAINING' : 'Dry',
                  color: s.isRaining ? Colors.red.shade700 : Colors.green.shade700,
                ),
                InfoTile(
                  icon: Icons.opacity,
                  label: 'Wetness',
                  value: s.rainPercent == null ? '--' : '${s.rainPercent}%',
                ),
                InfoTile(
                  icon: s.windowClosed ? Icons.window : Icons.sensor_window,
                  label: 'Window',
                  value: s.hasWindowState
                      ? (s.windowClosed ? 'CLOSED' : 'OPEN')
                      : '--',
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
            Text(
              'Wetness (raw ADC: ${s.rainRaw ?? '-'})',
              style: Theme.of(context).textTheme.bodySmall,
            ),
            const SizedBox(height: 4),
            LinearProgressIndicator(
              value: wetness,
              minHeight: 10,
              borderRadius: BorderRadius.circular(6),
            ),
            if (s.closedByRain)
              Padding(
                padding: const EdgeInsets.only(top: 8),
                child: Text(
                  'The window was closed automatically because of rain.',
                  style: Theme.of(context).textTheme.bodySmall,
                ),
              ),
          ],
        ),
      ),
    );
  }

  // --------------------------------------------------------------- control
  Widget _controlSection(BuildContext context, RainWindowState s, bool online) {
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            const Text(
              'Window control',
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
                          currentlyClosed: s.windowClosed,
                        ),
                      )
                  : null,
            ),
            const SizedBox(height: 8),
            Text(
              s.manualMode
                  ? 'Manual: the window only moves when you press the button (rain will not close it).'
                  : 'Auto: the window closes by itself when rain is detected.',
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
                          () => _service.setWindowManually(closed: !s.windowClosed),
                        )
                    : null,
                icon: Icon(
                  s.windowClosed ? Icons.open_in_full : Icons.close_fullscreen,
                ),
                label: Text(s.windowClosed ? 'Open window' : 'Close window'),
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
  Widget _settingsSection(BuildContext context, RainWindowState s) {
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
              'The rain ESP32 reads these values from Firebase every few seconds.',
              style: Theme.of(context).textTheme.bodySmall,
            ),
            const SizedBox(height: 12),
            SettingSlider(
              label: 'Rain threshold (wetness)',
              valueText: '${shown.rainThresholdPercent}%',
              value: shown.rainThresholdPercent.toDouble(),
              min: RainWindowSettings.thresholdMin.toDouble(),
              max: RainWindowSettings.thresholdMax.toDouble(),
              divisions:
                  RainWindowSettings.thresholdMax - RainWindowSettings.thresholdMin,
              helper: 'Lower = more sensitive. Rain must stay above it for 2 s.',
              onChanged: (v) => setState(() {
                _draft = shown.copyWith(rainThresholdPercent: v.round());
              }),
            ),
            SwitchListTile(
              contentPadding: EdgeInsets.zero,
              title: const Text('Re-open window when rain stops'),
              subtitle: const Text('Only if it was closed automatically by rain.'),
              value: shown.autoReopen,
              onChanged: (v) => setState(() {
                _draft = shown.copyWith(autoReopen: v);
              }),
            ),
            SettingSlider(
              label: 'Dry time before re-opening',
              valueText: '${shown.reopenDelaySec} s',
              value: shown.reopenDelaySec.toDouble(),
              min: RainWindowSettings.reopenDelayMin.toDouble(),
              max: RainWindowSettings.reopenDelayMax.toDouble(),
              divisions: (RainWindowSettings.reopenDelayMax -
                      RainWindowSettings.reopenDelayMin) ~/
                  5,
              onChanged: shown.autoReopen
                  ? (v) => setState(() {
                        _draft = shown.copyWith(reopenDelaySec: v.round());
                      })
                  : null,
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
      successMessage: 'Settings saved - the rain module will apply them shortly.',
    );
    if (ok && mounted) setState(() => _draft = null);
  }

  // ----------------------------------------------------------- device info
  Widget _deviceInfoSection(BuildContext context, RainWindowState s) {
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
