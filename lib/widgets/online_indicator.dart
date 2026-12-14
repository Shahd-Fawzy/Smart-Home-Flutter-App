import 'dart:async';

import 'package:material_ui/material_ui.dart';

import '../models/module_status.dart';

/// Rebuilds [builder] every few seconds so a module flips to "offline" even when
/// Firebase stops sending events (a dead ESP32 sends nothing at all).
class LastSeenBuilder extends StatefulWidget {
  const LastSeenBuilder({
    super.key,
    required this.lastSeen,
    required this.builder,
  });

  final DateTime? lastSeen;
  final Widget Function(BuildContext context, bool online) builder;

  @override
  State<LastSeenBuilder> createState() => _LastSeenBuilderState();
}

class _LastSeenBuilderState extends State<LastSeenBuilder> {
  Timer? _timer;

  @override
  void initState() {
    super.initState();
    _timer = Timer.periodic(const Duration(seconds: 5), (_) {
      if (mounted) setState(() {});
    });
  }

  @override
  void dispose() {
    _timer?.cancel();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) =>
      widget.builder(context, isModuleOnline(widget.lastSeen));
}

/// Small green/red pill: "ONLINE" / "OFFLINE".
class OnlinePill extends StatelessWidget {
  const OnlinePill({super.key, required this.online});

  final bool online;

  @override
  Widget build(BuildContext context) {
    final color = online ? Colors.green.shade700 : Colors.red.shade700;
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 4),
      decoration: BoxDecoration(
        color: color.withValues(alpha: 0.12),
        borderRadius: BorderRadius.circular(20),
        border: Border.all(color: color.withValues(alpha: 0.5)),
      ),
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          Icon(Icons.circle, size: 10, color: color),
          const SizedBox(width: 6),
          Text(
            online ? 'ONLINE' : 'OFFLINE',
            style: TextStyle(
              color: color,
              fontSize: 12,
              fontWeight: FontWeight.w700,
            ),
          ),
        ],
      ),
    );
  }
}

/// "5 s ago", "3 min ago", "never" ...
String describeLastSeen(DateTime? lastSeen, {DateTime? now}) {
  if (lastSeen == null) return 'never';
  final diff = (now ?? DateTime.now()).difference(lastSeen);
  if (diff.inSeconds < 5) return 'just now';
  if (diff.inSeconds < 60) return '${diff.inSeconds} s ago';
  if (diff.inMinutes < 60) return '${diff.inMinutes} min ago';
  if (diff.inHours < 48) return '${diff.inHours} h ago';
  return '${diff.inDays} days ago';
}
