```dart
import 'package:flutter/material.dart';

import '../services/firebase_service.dart';
import '../widgets/room_card.dart';
import '../widgets/garage_card.dart';
import '../widgets/rain_window_card.dart';
import '../widgets/smart_lock_card.dart';
import 'login_screen.dart';

class DashboardScreen extends StatelessWidget {
  const DashboardScreen({super.key});

  @override
  Widget build(BuildContext context) {
    final service = FirebaseService();

    return Scaffold(
      appBar: AppBar(
        title: const Text('Smart Home Dashboard'),
        backgroundColor: Colors.indigo,
        foregroundColor: Colors.white,
        actions: [
          IconButton(
            icon: const Icon(Icons.logout),
            onPressed: () async {
              await service.signOut();

              if (context.mounted) {
                Navigator.pushReplacement(
                  context,
                  MaterialPageRoute(
                    builder: (_) => const LoginScreen(),
                  ),
                );
              }
            },
          ),
        ],
      ),

      body: StreamBuilder(
        stream: service.getDevicesStream(),

        builder: (context, snapshot) {
          if (snapshot.connectionState == ConnectionState.waiting) {
            return const Center(
              child: CircularProgressIndicator(),
            );
          }

          if (snapshot.hasError) {
            return Center(
              child: Text('Firebase Error: ${snapshot.error}'),
            );
          }

          if (!snapshot.hasData ||
              snapshot.data!.snapshot.value == null) {
            return const Center(
              child: Text('No device data found in Firebase'),
            );
          }

          final rootValue = snapshot.data!.snapshot.value;

          if (rootValue is! Map) {
            return const Center(
              child: Text('Invalid Firebase database structure'),
            );
          }

          final devices = Map<dynamic, dynamic>.from(rootValue);

          final roomData = devices['room_module'] ?? {};

          // Read Smart Lock data safely
          final smartLockValue = devices['smart_lock_module'];

          final smartLockData = smartLockValue is Map
              ? Map<dynamic, dynamic>.from(smartLockValue)
              : <dynamic, dynamic>{};

          return ListView(
            children: [
              // Room Module
              RoomCard(data: roomData),

              // Garage Module
              const GarageCard(),

              // Rain Window Module
              const RainWindowCard(),

              // Smart Lock Module
              SmartLockCard(data: smartLockData),
            ],
          );
        },
      ),
    );
  }
}
```
