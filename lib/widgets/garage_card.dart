import 'package:material_ui/material_ui.dart';

import '../models/garage_state.dart';
import '../screens/garage_screen.dart';
import '../services/garage_service.dart';
import 'alert_banner.dart';
import 'command_feedback.dart';
import 'info_tile.dart';
import 'module_stream_builder.dart';
import 'online_indicator.dart';

/// Dashboard card for the Smart Garage module: live readings, alert, quick
/// barrier control. Tapping it opens [GarageScreen].
class GarageCard extends StatefulWidget {
  const GarageCard({super.key});

  @override
  State<GarageCard> createState() => _GarageCardState();
}

class _GarageCardState extends State<GarageCard> {
  final GarageService _service = GarageService();

  void _openDetails() {
    Navigator.of(context).push(
      MaterialPageRoute<void>(builder: (_) => const GarageScreen()),
    );
  }

  @override
  Widget build(BuildContext context) {
    return Card(
      margin: const EdgeInsets.symmetric(horizontal: 12, vertical: 6),
      elevation: 3,
      clipBehavior: Clip.antiAlias,
      shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(16)),
      child: InkWell(
        onTap: _openDetails,
        child: Padding(
          padding: const EdgeInsets.all(16),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              ModuleStreamBuilder<GarageState>(
                streamFactory: _service.watch,
                emptyMessage:
                    'No data from the garage module yet.\nIs the ESP32 powered on and connected to WiFi?',
                builder: _buildContent,
              ),
            ],
          ),
        ),
      ),
    );
  }

  Widget _buildContent(BuildContext context, GarageState s) {
    final scheme = Theme.of(context).colorScheme;
    return LastSeenBuilder(
      lastSeen: s.status.lastSeen,
      builder: (context, online) {
        return Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              children: [
                Icon(Icons.garage, color: scheme.primary, size: 28),
                const SizedBox(width: 8),
                const Expanded(
                  child: Text(
                    'Garage Module',
                    style: TextStyle(fontSize: 18, fontWeight: FontWeight.bold),
                  ),
                ),
                OnlinePill(online: online),
                const Icon(Icons.chevron_right),
              ],
            ),
            const SizedBox(height: 12),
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
                  label: 'Barrier (${s.manualMode ? 'manual' : 'auto'})',
                  value: s.hasGateState ? (s.gateOpen ? 'OPEN' : 'CLOSED') : '--',
                ),
              ],
            ),
            const SizedBox(height: 12),
            Row(
              children: [
                FilledButton.icon(
                  onPressed: online
                      ? () => sendCommand(
                            context,
                            () => _service.setGateManually(!s.gateOpen),
                          )
                      : null,
                  icon: Icon(s.gateOpen ? Icons.lock : Icons.lock_open),
                  label: Text(s.gateOpen ? 'Close barrier' : 'Open barrier'),
                ),
                const SizedBox(width: 8),
                if (s.manualMode)
                  TextButton(
                    onPressed: online
                        ? () => sendCommand(
                              context,
                              () => _service.setAutoMode(
                                true,
                                currentlyOpen: s.gateOpen,
                              ),
                            )
                        : null,
                    child: const Text('Back to auto'),
                  ),
              ],
            ),
          ],
        );
      },
    );
  }
}
