import 'package:material_ui/material_ui.dart';

import '../models/rain_window_state.dart';
import '../screens/rain_window_screen.dart';
import '../services/rain_window_service.dart';
import 'alert_banner.dart';
import 'command_feedback.dart';
import 'info_tile.dart';
import 'module_stream_builder.dart';
import 'online_indicator.dart';

/// Dashboard card for the Smart Rain & Window module: live readings, rain
/// alert, quick window control. Tapping it opens [RainWindowScreen].
class RainWindowCard extends StatefulWidget {
  const RainWindowCard({super.key});

  @override
  State<RainWindowCard> createState() => _RainWindowCardState();
}

class _RainWindowCardState extends State<RainWindowCard> {
  final RainWindowService _service = RainWindowService();

  void _openDetails() {
    Navigator.of(context).push(
      MaterialPageRoute<void>(builder: (_) => const RainWindowScreen()),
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
              ModuleStreamBuilder<RainWindowState>(
                streamFactory: _service.watch,
                emptyMessage:
                    'No data from the rain module yet.\nIs the ESP32 powered on and connected to WiFi?',
                builder: _buildContent,
              ),
            ],
          ),
        ),
      ),
    );
  }

  Widget _buildContent(BuildContext context, RainWindowState s) {
    final scheme = Theme.of(context).colorScheme;
    return LastSeenBuilder(
      lastSeen: s.status.lastSeen,
      builder: (context, online) {
        return Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              children: [
                Icon(Icons.water_drop, color: scheme.primary, size: 28),
                const SizedBox(width: 8),
                const Expanded(
                  child: Text(
                    'Rain & Window Module',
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
                  label: 'Window (${s.manualMode ? 'manual' : 'auto'})',
                  value: s.hasWindowState
                      ? (s.windowClosed ? 'CLOSED' : 'OPEN')
                      : '--',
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
                            () => _service.setWindowManually(
                              closed: !s.windowClosed,
                            ),
                          )
                      : null,
                  icon: Icon(s.windowClosed ? Icons.open_in_full : Icons.close_fullscreen),
                  label: Text(s.windowClosed ? 'Open window' : 'Close window'),
                ),
                const SizedBox(width: 8),
                if (s.manualMode)
                  TextButton(
                    onPressed: online
                        ? () => sendCommand(
                              context,
                              () => _service.setAutoMode(
                                true,
                                currentlyClosed: s.windowClosed,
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
