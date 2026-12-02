import 'package:firebase_database/firebase_database.dart';

/// Reports whether this phone currently has a live connection to Firebase.
class ConnectionService {
  ConnectionService({FirebaseDatabase? database})
      : _ref = (database ?? FirebaseDatabase.instance).ref('.info/connected');

  final DatabaseReference _ref;

  Stream<bool> watch() => _ref.onValue.map((e) => e.snapshot.value == true);
}
