import 'package:material_ui/material_ui.dart';

import '../services/auth_service.dart';
import '../widgets/connection_banner.dart';
import '../widgets/door_card.dart';
import '../widgets/garage_card.dart';
import '../widgets/rain_window_card.dart';
import '../widgets/room_card.dart';

/// Live dashboard: one card per ESP32 module. Every card listens to its own
/// Firebase node with a StreamBuilder, so values update without refreshing.
class DashboardScreen extends StatelessWidget {
  const DashboardScreen({super.key});

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(
        title: const Text('Smart Home Dashboard'),
        backgroundColor: Colors.indigo,
        foregroundColor: Colors.white,
        actions: [
          IconButton(
            tooltip: 'Logout',
            icon: const Icon(Icons.logout),
            // main.dart listens to the login state and shows the login screen.
            onPressed: () => AuthService().signOut(),
          ),
        ],
      ),
      body: ListView(
        padding: const EdgeInsets.symmetric(vertical: 8),
        children: const [
          Padding(
            padding: EdgeInsets.symmetric(horizontal: 12),
            child: ConnectionBanner(), // shown only when the phone is offline
          ),
          DoorCard(),
          RoomCard(),
          GarageCard(),
          RainWindowCard(),
        ],
      ),
    );
  }
}
