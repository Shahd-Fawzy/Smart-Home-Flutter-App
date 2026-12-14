import 'package:firebase_auth/firebase_auth.dart';

/// All Firebase Authentication code (email + password login).
class AuthService {
  final FirebaseAuth _auth = FirebaseAuth.instance;

  /// Emits the logged-in user, or null after logout.
  Stream<User?> authStateChanges() => _auth.authStateChanges();

  /// Returns null on success, or an error message to show on the login screen.
  Future<String?> signIn(String email, String password) async {
    if (email.trim().isEmpty || password.isEmpty) {
      return 'Please enter your email and password.';
    }
    try {
      await _auth.signInWithEmailAndPassword(
        email: email.trim(),
        password: password,
      );
      return null;
    } on FirebaseAuthException catch (e) {
      switch (e.code) {
        case 'invalid-email':
          return 'That email address is not valid.';
        case 'user-not-found':
        case 'wrong-password':
        case 'invalid-credential':
          return 'Wrong email or password.';
        case 'network-request-failed':
          return 'No internet connection.';
        default:
          return 'Login failed: ${e.message ?? e.code}';
      }
    } catch (e) {
      return 'Login failed: $e';
    }
  }

  Future<void> signOut() => _auth.signOut();
}
