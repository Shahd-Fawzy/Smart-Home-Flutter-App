import 'dart:async';

import 'package:material_ui/material_ui.dart';

import '../services/connection_service.dart';
import 'alert_banner.dart';

/// Shows "No internet connection" when the phone has been disconnected from
/// Firebase for more than 3 seconds (avoids flashing during app start-up).
/// Renders nothing while connected.
class ConnectionBanner extends StatefulWidget {
  const ConnectionBanner({super.key});

  @override
  State<ConnectionBanner> createState() => _ConnectionBannerState();
}

class _ConnectionBannerState extends State<ConnectionBanner> {
  final ConnectionService _service = ConnectionService();
  StreamSubscription<bool>? _subscription;
  Timer? _debounce;
  bool _offline = false;

  @override
  void initState() {
    super.initState();
    _subscription = _service.watch().listen(
      (connected) {
        _debounce?.cancel();
        if (connected) {
          if (_offline && mounted) setState(() => _offline = false);
        } else {
          _debounce = Timer(const Duration(seconds: 3), () {
            if (mounted) setState(() => _offline = true);
          });
        }
      },
      onError: (_) {},
    );
  }

  @override
  void dispose() {
    _debounce?.cancel();
    _subscription?.cancel();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    if (!_offline) return const SizedBox.shrink();
    return const AlertBanner(
      message: 'No internet connection - showing the last known data',
      critical: false,
      icon: Icons.wifi_off_rounded,
    );
  }
}
