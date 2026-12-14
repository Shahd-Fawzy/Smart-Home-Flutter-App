import 'package:firebase_database/firebase_database.dart';

import '../models/door_state.dart';

/// All Firebase access for the Door module. Path: devices/door_module
class DoorService {
  final DatabaseReference _ref =
      FirebaseDatabase.instance.ref('devices/door_module');

  /// Live state. Emits null while the module node does not exist yet.
  Stream<DoorState?> watch() =>
      _ref.onValue.map((e) => DoorState.fromSnapshotValue(e.snapshot.value));

  /// Opens or locks the door (`commands/lock` = "OPEN" / "LOCKED").
  Future<void> setDoorOpen(bool open) =>
      _ref.child('commands/lock').set(open ? 'OPEN' : 'LOCKED');

  /// Saves the auto-lock rule; the ESP32 reads it every 2 s.
  Future<void> saveSettings({required bool autoLock, required int autoLockSec}) =>
      _ref.child('settings').update({
        'autoLock': autoLock,
        'autoLockSec': autoLockSec,
      });
}
