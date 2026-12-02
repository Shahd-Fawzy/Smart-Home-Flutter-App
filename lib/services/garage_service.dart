import 'package:firebase_database/firebase_database.dart';

import '../models/garage_state.dart';

/// All Firebase access for the Smart Garage module lives here (no Firebase
/// calls inside widgets). Path: devices/garage_module
class GarageService {
  GarageService({FirebaseDatabase? database})
      : _ref = (database ?? FirebaseDatabase.instance)
            .ref('devices/garage_module');

  final DatabaseReference _ref;

  /// Live state. Emits null while the module node does not exist yet.
  Stream<GarageState?> watch() =>
      _ref.onValue.map((e) => GarageState.fromSnapshotValue(e.snapshot.value));

  /// Manual override: puts the module in manual mode and opens/closes the barrier
  /// in a single atomic write so the ESP32 never sees a half-applied command.
  Future<void> setGateManually(bool open) => _ref.update({
        'commands/mode': 'manual',
        'commands/gateOpen': open,
      });

  /// Switches between automatic (sensor driven) and manual mode.
  /// [currentlyOpen] keeps the barrier where it is when entering manual mode.
  Future<void> setAutoMode(bool auto, {required bool currentlyOpen}) {
    if (auto) return _ref.child('commands/mode').set('auto');
    return _ref.update({
      'commands/mode': 'manual',
      'commands/gateOpen': currentlyOpen,
    });
  }

  /// Saves automation thresholds; the ESP32 re-reads them every few seconds.
  Future<void> saveSettings(GarageSettings settings) =>
      _ref.child('settings').update(settings.toMap());
}
