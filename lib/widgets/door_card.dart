import 'package:material_ui/material_ui.dart';

import '../models/door_state.dart';
import '../services/door_service.dart';
import 'alert_banner.dart';
import 'command_feedback.dart';
import 'info_tile.dart';
import 'module_stream_builder.dart';
import 'online_indicator.dart';
import 'setting_slider.dart';

/// Dashboard card for the Door module (RFID lock, door servo, buzzer).
/// Student: `STUDENT NAME` (fill in)
class DoorCard extends StatefulWidget {
  const DoorCard({super.key});

  @override
  State<DoorCard> createState() => _DoorCardState();
}

class _DoorCardState extends State<DoorCard> {
  final DoorService _service = DoorService();

  /// Auto-lock time the user is editing (null = show the saved value).
  int? _draftAutoLockSec;

  @override
  Widget build(BuildContext context) {
    return Card(
      margin: const EdgeInsets.symmetric(horizontal: 12, vertical: 6),
      elevation: 3,
      shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(16)),
      child: Padding(
        padding: const EdgeInsets.all(16),
        child: ModuleStreamBuilder<DoorState>(
          streamFactory: _service.watch,
          emptyMessage:
              'No data from the door module yet.\nIs the ESP32 powered on and connected to WiFi?',
          builder: _buildContent,
        ),
      ),
    );
  }

  Widget _buildContent(BuildContext context, DoorState s) {
    final scheme = Theme.of(context).colorScheme;
    final autoLockSec = _draftAutoLockSec ?? s.autoLockSec;
    final accessColor = s.lastAccess == 'granted'
        ? Colors.green.shade700
        : s.lastAccess == 'denied'
            ? Colors.red.shade700
            : null;

    return LastSeenBuilder(
      lastSeen: s.status.lastSeen,
      builder: (context, online) {
        return Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            // Title + online/offline
            Row(
              children: [
                Icon(Icons.door_front_door, color: scheme.primary, size: 28),
                const SizedBox(width: 8),
                const Expanded(
                  child: Text(
                    'Door Module',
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
            else if (s.alert.active)
              AlertBanner(message: s.alert.message),

            // Readings
            Wrap(
              spacing: 8,
              runSpacing: 8,
              children: [
                InfoTile(
                  icon: s.doorOpen ? Icons.lock_open : Icons.lock,
                  label: 'Door',
                  value: s.hasLockState ? (s.doorOpen ? 'OPEN' : 'LOCKED') : '--',
                  color: s.doorOpen ? Colors.orange.shade800 : Colors.green.shade700,
                ),
                InfoTile(
                  icon: Icons.verified_user,
                  label: 'Last access',
                  value: s.lastAccess.toUpperCase(),
                  color: accessColor,
                ),
                InfoTile(
                  icon: Icons.nfc,
                  label: 'Last card',
                  value: s.lastCardUid ?? 'None',
                ),
              ],
            ),
            const SizedBox(height: 12),

            // Control
            FilledButton.icon(
              onPressed: online
                  ? () => sendCommand(
                        context,
                        () => _service.setDoorOpen(!s.doorOpen),
                      )
                  : null,
              icon: Icon(s.doorOpen ? Icons.lock : Icons.lock_open),
              label: Text(s.doorOpen ? 'Lock door' : 'Open door'),
            ),
            const Divider(),

            // Automation settings
            SwitchListTile(
              contentPadding: EdgeInsets.zero,
              title: const Text('Auto-lock'),
              subtitle: const Text('Lock the door again after a few seconds.'),
              value: s.autoLock,
              onChanged: (v) => sendCommand(
                context,
                () => _service.saveSettings(autoLock: v, autoLockSec: s.autoLockSec),
              ),
            ),
            SettingSlider(
              label: 'Auto-lock after',
              valueText: '$autoLockSec s',
              value: autoLockSec.toDouble(),
              min: 2,
              max: 60,
              divisions: 58,
              onChanged: s.autoLock
                  ? (v) => setState(() => _draftAutoLockSec = v.round())
                  : null,
            ),
            if (_draftAutoLockSec != null && _draftAutoLockSec != s.autoLockSec)
              FilledButton.icon(
                onPressed: () async {
                  final ok = await sendCommand(
                    context,
                    () => _service.saveSettings(
                      autoLock: s.autoLock,
                      autoLockSec: _draftAutoLockSec!,
                    ),
                    successMessage: 'Auto-lock time saved',
                  );
                  if (ok && mounted) setState(() => _draftAutoLockSec = null);
                },
                icon: const Icon(Icons.save),
                label: const Text('Save auto-lock time'),
              ),
          ],
        );
      },
    );
  }
}
