import 'package:firebase_database/firebase_database.dart';

import '../models/rain_window_state.dart';

/// All Firebase access for the Smart Rain & Window module lives here.
/// Path: devices/rain_module  (key `roofClosed` is kept from the original dashboard).
class RainWindowService {
  RainWindowService({FirebaseDatabase? database})
      : _ref = (database ?? FirebaseDatabase.instance).ref('devices/rain_module');

  final DatabaseReference _ref;

  /// Live state. Emits null while the module node does not exist yet.
  Stream<RainWindowState?> watch() => _ref.onValue
      .map((e) => RainWindowState.fromSnapshotValue(e.snapshot.value));

  /// Manual override: puts the module in manual mode and opens/closes the window
  /// in a single atomic write.
  Future<void> setWindowManually({required bool closed}) => _ref.update({
        'commands/mode': 'manual',
        'commands/roofClosed': closed,
      });

  /// Switches between automatic (rain driven) and manual mode.
  /// [currentlyClosed] keeps the window where it is when entering manual mode.
  Future<void> setAutoMode(bool auto, {required bool currentlyClosed}) {
    if (auto) return _ref.child('commands/mode').set('auto');
    return _ref.update({
      'commands/mode': 'manual',
      'commands/roofClosed': currentlyClosed,
    });
  }

  /// Saves automation rules; the ESP32 re-reads them every few seconds.
  Future<void> saveSettings(RainWindowSettings settings) =>
      _ref.child('settings').update(settings.toMap());
}
