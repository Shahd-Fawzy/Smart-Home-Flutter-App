import 'package:firebase_database/firebase_database.dart';

import '../models/room_state.dart';

/// All Firebase access for the Room module. Path: devices/room_module
class RoomService {
  final DatabaseReference _ref =
      FirebaseDatabase.instance.ref('devices/room_module');

  /// Live state. Emits null while the module node does not exist yet.
  Stream<RoomState?> watch() =>
      _ref.onValue.map((e) => RoomState.fromSnapshotValue(e.snapshot.value));

  /// Turns the LED on/off. Switches the module to manual mode in the same write.
  Future<void> setLed(bool on) => _ref.update({
        'commands/mode': 'manual',
        'commands/led': on,
      });

  /// Opens/closes the curtain. Switches the module to manual mode in the same write.
  Future<void> setCurtainOpen(bool open) => _ref.update({
        'commands/mode': 'manual',
        'commands/curtainOpen': open,
      });

  /// Gives control back to the light sensor.
  Future<void> setAutoMode() => _ref.child('commands/mode').set('auto');

  /// Saves the automation threshold; the ESP32 reads it every 2 s.
  Future<void> saveDarkThreshold(int value) =>
      _ref.child('settings/darkThreshold').set(value);
}
