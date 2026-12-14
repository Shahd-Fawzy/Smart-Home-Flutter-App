import 'package:material_ui/material_ui.dart';

/// Prominent banner for critical events (rain, sensor fault) and warnings
/// (module offline).
class AlertBanner extends StatelessWidget {
  const AlertBanner({
    super.key,
    required this.message,
    this.critical = true,
    this.icon,
  });

  final String message;

  /// true = red (critical event), false = amber (warning / info).
  final bool critical;
  final IconData? icon;

  @override
  Widget build(BuildContext context) {
    final color = critical ? Colors.red.shade700 : Colors.orange.shade800;
    return Semantics(
      liveRegion: true,
      child: Container(
        width: double.infinity,
        margin: const EdgeInsets.only(bottom: 12),
        padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 10),
        decoration: BoxDecoration(
          color: color.withValues(alpha: 0.10),
          borderRadius: BorderRadius.circular(12),
          border: Border.all(color: color.withValues(alpha: 0.6)),
        ),
        child: Row(
          children: [
            Icon(
              icon ??
                  (critical
                      ? Icons.warning_amber_rounded
                      : Icons.info_outline_rounded),
              color: color,
            ),
            const SizedBox(width: 10),
            Expanded(
              child: Text(
                message,
                style: TextStyle(color: color, fontWeight: FontWeight.w600),
              ),
            ),
          ],
        ),
      ),
    );
  }
}
