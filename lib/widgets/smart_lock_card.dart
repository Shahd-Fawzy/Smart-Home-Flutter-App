import 'package:flutter/material.dart';

class SmartLockCard extends StatelessWidget {
  final Map<dynamic, dynamic> data;

  const SmartLockCard({super.key, required this.data});

  Map<dynamic, dynamic> _readMap(dynamic value) {
    if (value is Map) {
      return Map<dynamic, dynamic>.from(value);
    }
    return {};
  }

  bool _readBool(dynamic value) {
    return value == true || value.toString().toLowerCase() == 'true';
  }

  Widget _statusTile({
    required IconData icon,
    required String label,
    required String value,
    required Color color,
  }) {
    return Container(
      width: 145,
      padding: const EdgeInsets.all(12),
      decoration: BoxDecoration(
        color: color.withOpacity(0.08),
        borderRadius: BorderRadius.circular(12),
        border: Border.all(color: color.withOpacity(0.25)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Icon(icon, color: color, size: 26),
          const SizedBox(height: 8),
          Text(label, style: const TextStyle(fontWeight: FontWeight.bold)),
          const SizedBox(height: 4),
          Text(
            value,
            style: TextStyle(color: color, fontWeight: FontWeight.w600),
          ),
        ],
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    final status = _readMap(data['status']);
    final sensors = _readMap(data['sensors']);

    final lockStatus = status['lockStatus']?.toString() ?? 'locked';

    final accessResult = status['accessResult']?.toString() ?? 'none';

    final buzzer = _readBool(status['buzzer']);
    final greenLED = _readBool(status['greenLED']);
    final redLED = _readBool(status['redLED']);

    final servo = status['servo']?.toString() ?? 'closed';

    final cardDetected = _readBool(sensors['cardDetected']);

    final lastCardUID = sensors['lastCardUID']?.toString() ?? 'None';

    final accessCount = status['accessCount'] ?? 0;

    final isUnlocked = lockStatus.toLowerCase() == 'unlocked';

    final lockColor = isUnlocked ? Colors.green : Colors.red;

    final accessColor = accessResult == 'granted'
        ? Colors.green
        : accessResult == 'denied'
        ? Colors.red
        : Colors.grey;

    return Card(
      margin: const EdgeInsets.symmetric(horizontal: 12, vertical: 6),
      shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(16)),
      child: Padding(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            // Card heading
            Row(
              children: [
                const Icon(
                  Icons.door_front_door,
                  color: Colors.indigo,
                  size: 30,
                ),
                const SizedBox(width: 10),
                const Expanded(
                  child: Text(
                    'Smart Door Lock',
                    style: TextStyle(fontSize: 18, fontWeight: FontWeight.bold),
                  ),
                ),
                Icon(
                  isUnlocked ? Icons.lock_open : Icons.lock,
                  color: lockColor,
                ),
              ],
            ),

            const SizedBox(height: 16),

            // Main door status
            Container(
              width: double.infinity,
              padding: const EdgeInsets.all(14),
              decoration: BoxDecoration(
                color: lockColor.withOpacity(0.08),
                borderRadius: BorderRadius.circular(12),
              ),
              child: Column(
                children: [
                  Text(
                    lockStatus.toUpperCase(),
                    style: TextStyle(
                      fontSize: 22,
                      fontWeight: FontWeight.bold,
                      color: lockColor,
                    ),
                  ),
                  const SizedBox(height: 4),
                  Text(isUnlocked ? 'Door is unlocked' : 'Door is locked'),
                ],
              ),
            ),

            const SizedBox(height: 16),

            const Text(
              'Hardware Status',
              style: TextStyle(fontWeight: FontWeight.bold, fontSize: 16),
            ),

            const SizedBox(height: 10),

            Wrap(
              spacing: 10,
              runSpacing: 10,
              children: [
                _statusTile(
                  icon: Icons.lightbulb,
                  label: 'Green LED',
                  value: greenLED ? 'ON' : 'OFF',
                  color: greenLED ? Colors.green : Colors.grey,
                ),
                _statusTile(
                  icon: Icons.lightbulb,
                  label: 'Red LED',
                  value: redLED ? 'ON' : 'OFF',
                  color: redLED ? Colors.red : Colors.grey,
                ),
                _statusTile(
                  icon: Icons.volume_up,
                  label: 'Buzzer',
                  value: buzzer ? 'ON' : 'OFF',
                  color: buzzer ? Colors.red : Colors.grey,
                ),
                _statusTile(
                  icon: Icons.settings,
                  label: 'Servo',
                  value: servo.toUpperCase(),
                  color: Colors.indigo,
                ),
              ],
            ),

            const SizedBox(height: 16),
            const Divider(),

            const Text(
              'RFID Information',
              style: TextStyle(fontWeight: FontWeight.bold, fontSize: 16),
            ),

            const SizedBox(height: 8),

            ListTile(
              contentPadding: EdgeInsets.zero,
              leading: Icon(
                Icons.credit_card,
                color: cardDetected ? Colors.green : Colors.grey,
              ),
              title: const Text('Card Detection'),
              subtitle: Text(
                cardDetected ? 'Card detected' : 'No card detected',
              ),
            ),

            ListTile(
              contentPadding: EdgeInsets.zero,
              leading: const Icon(Icons.nfc),
              title: const Text('Last Card UID'),
              subtitle: Text(lastCardUID),
            ),

            ListTile(
              contentPadding: EdgeInsets.zero,
              leading: Icon(Icons.verified_user, color: accessColor),
              title: const Text('Last Access Result'),
              subtitle: Text(
                accessResult.toUpperCase(),
                style: TextStyle(
                  color: accessColor,
                  fontWeight: FontWeight.bold,
                ),
              ),
            ),

            const Divider(),

            Row(
              mainAxisAlignment: MainAxisAlignment.spaceBetween,
              children: [
                const Text(
                  'Total Access Attempts',
                  style: TextStyle(fontWeight: FontWeight.w600),
                ),
                Text(
                  accessCount.toString(),
                  style: const TextStyle(
                    fontWeight: FontWeight.bold,
                    fontSize: 18,
                  ),
                ),
              ],
            ),
          ],
        ),
      ),
    );
  }
}
