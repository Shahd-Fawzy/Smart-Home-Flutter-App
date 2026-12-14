import 'package:material_ui/material_ui.dart';

import '../models/room_state.dart';
import '../services/room_service.dart';
import 'alert_banner.dart';
import 'command_feedback.dart';
import 'info_tile.dart';
import 'module_stream_builder.dart';
import 'online_indicator.dart';
import 'setting_slider.dart';

/// Dashboard card for the Room module (LDR, LED, curtain).
/// Student: `STUDENT NAME` (fill in)
class RoomCard extends StatefulWidget {
  const RoomCard({super.key});

  @override
  State<RoomCard> createState() => _RoomCardState();
}

class _RoomCardState extends State<RoomCard> {
  final RoomService _service = RoomService();

  /// Threshold the user is editing (null = show the saved value).
  int? _draftThreshold;

  @override
  Widget build(BuildContext context) {
    return Card(
      margin: const EdgeInsets.symmetric(horizontal: 12, vertical: 6),
      elevation: 3,
      shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(16)),
      child: Padding(
        padding: const EdgeInsets.all(16),
        child: ModuleStreamBuilder<RoomState>(
          streamFactory: _service.watch,
          emptyMessage:
              'No data from the room module yet.\nIs the ESP32 powered on and connected to WiFi?',
          builder: _buildContent,
        ),
      ),
    );
  }

  Widget _buildContent(BuildContext context, RoomState s) {
    final scheme = Theme.of(context).colorScheme;
    final threshold = _draftThreshold ?? s.darkThreshold;

    return LastSeenBuilder(
      lastSeen: s.status.lastSeen,
      builder: (context, online) {
        return Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            // Title + online/offline
            Row(
              children: [
                Icon(Icons.meeting_room, color: scheme.primary, size: 28),
                const SizedBox(width: 8),
                const Expanded(
                  child: Text(
                    'Room Module',
                    style: TextStyle(fontSize: 18, fontWeight: FontWeight.bold),
                  ),
                ),
                OnlinePill(online: online),
              ],
            ),
            const SizedBox(height: 12),

            // Alerts
            if (!online)
              AlertBanner(
                critical: false,
                icon: Icons.portable_wifi_off_rounded,
                message: s.status.hasHeartbeat
                    ? 'Module offline - last seen ${describeLastSeen(s.status.lastSeen)}. Controls disabled.'
                    : 'Module has never reported. Controls disabled.',
              )
            else if (s.isDark)
              const AlertBanner(
                critical: false,
                icon: Icons.nightlight_round,
                message: 'It is dark in the room.',
              ),

            // Readings
            Wrap(
              spacing: 8,
              runSpacing: 8,
              children: [
                InfoTile(
                  icon: Icons.light_mode,
                  label: 'Light level',
                  value: s.lightLevel?.toString() ?? '--',
                ),
                InfoTile(
                  icon: s.isDark ? Icons.dark_mode : Icons.wb_sunny,
                  label: 'Room',
                  value: s.isDark ? 'Dark' : 'Bright',
                ),
                InfoTile(
                  icon: Icons.lightbulb,
                  label: 'LED (${s.manualMode ? 'manual' : 'auto'})',
                  value: s.hasActuatorState ? (s.ledOn ? 'ON' : 'OFF') : '--',
                  color: s.ledOn ? Colors.amber.shade800 : null,
                ),
                InfoTile(
                  icon: Icons.curtains,
                  label: 'Curtain',
                  value: s.hasActuatorState
                      ? (s.curtainOpen ? 'OPEN' : 'CLOSED')
                      : '--',
                ),
              ],
            ),
            const SizedBox(height: 8),

            // Controls (switching one puts the module in manual mode)
            SwitchListTile(
              contentPadding: EdgeInsets.zero,
              title: const Text('LED'),
              value: s.ledOn,
              onChanged: online
                  ? (v) => sendCommand(context, () => _service.setLed(v))
                  : null,
            ),
            SwitchListTile(
              contentPadding: EdgeInsets.zero,
              title: const Text('Curtain open'),
              value: s.curtainOpen,
              onChanged: online
                  ? (v) =>
                      sendCommand(context, () => _service.setCurtainOpen(v))
                  : null,
            ),
            if (s.manualMode)
              TextButton(
                onPressed: online
                    ? () => sendCommand(context, _service.setAutoMode)
                    : null,
                child: const Text('Back to auto (light sensor)'),
              ),
            const Divider(),

            // Automation setting
            SettingSlider(
              label: 'Dark threshold (LDR value)',
              valueText: '$threshold',
              value: threshold.toDouble(),
              min: 100,
              max: 4000,
              divisions: 78,
              helper: 'The room counts as dark when the LDR reading passes this value.',
              onChanged: (v) => setState(() => _draftThreshold = v.round()),
            ),
            if (_draftThreshold != null && _draftThreshold != s.darkThreshold)
              FilledButton.icon(
                onPressed: () async {
                  final ok = await sendCommand(
                    context,
                    () => _service.saveDarkThreshold(_draftThreshold!),
                    successMessage: 'Threshold saved',
                  );
                  if (ok && mounted) setState(() => _draftThreshold = null);
                },
                icon: const Icon(Icons.save),
                label: const Text('Save threshold'),
              ),
          ],
        );
      },
    );
  }
}
