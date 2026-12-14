import 'dart:async';

import 'package:material_ui/material_ui.dart';

/// Runs a Firebase write and reports the outcome in a SnackBar, so a failed
/// command (no internet, permission denied) is never silent.
Future<bool> sendCommand(
  BuildContext context,
  Future<void> Function() action, {
  String? successMessage,
}) async {
  final messenger = ScaffoldMessenger.of(context);
  try {
    await action().timeout(const Duration(seconds: 8));
    if (successMessage != null) {
      messenger
        ..hideCurrentSnackBar()
        ..showSnackBar(SnackBar(content: Text(successMessage)));
    }
    return true;
  } on TimeoutException {
    messenger
      ..hideCurrentSnackBar()
      ..showSnackBar(const SnackBar(
        content: Text(
          'Not confirmed yet - no connection to Firebase. The command is queued and '
          'will be sent when the connection returns.',
        ),
      ));
  } catch (e) {
    messenger
      ..hideCurrentSnackBar()
      ..showSnackBar(SnackBar(content: Text('Command failed: $e')));
  }
  return false;
}
