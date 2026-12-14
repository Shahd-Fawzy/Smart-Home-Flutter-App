import 'package:material_ui/material_ui.dart';

/// StreamBuilder wrapper with the three states every module needs:
/// loading, error (with retry) and empty (module never wrote any data).
///
/// The stream is created once and kept in State, so rebuilding the parent
/// (e.g. the dashboard refreshing every second) never re-subscribes.
class ModuleStreamBuilder<T> extends StatefulWidget {
  const ModuleStreamBuilder({
    super.key,
    required this.streamFactory,
    required this.builder,
    this.emptyMessage = 'No data yet. Is the module powered on?',
  });

  final Stream<T?> Function() streamFactory;
  final Widget Function(BuildContext context, T data) builder;
  final String emptyMessage;

  @override
  State<ModuleStreamBuilder<T>> createState() => _ModuleStreamBuilderState<T>();
}

class _ModuleStreamBuilderState<T> extends State<ModuleStreamBuilder<T>> {
  late Stream<T?> _stream;

  @override
  void initState() {
    super.initState();
    _stream = widget.streamFactory();
  }

  void _retry() => setState(() => _stream = widget.streamFactory());

  @override
  Widget build(BuildContext context) {
    return StreamBuilder<T?>(
      stream: _stream,
      builder: (context, snapshot) {
        if (snapshot.hasError) {
          return _Message(
            icon: Icons.cloud_off_rounded,
            text: 'Could not load data.\n${snapshot.error}',
            action: TextButton.icon(
              onPressed: _retry,
              icon: const Icon(Icons.refresh),
              label: const Text('Retry'),
            ),
          );
        }
        if (!snapshot.hasData) {
          if (snapshot.connectionState == ConnectionState.waiting) {
            return const Padding(
              padding: EdgeInsets.all(24),
              child: Center(child: CircularProgressIndicator()),
            );
          }
          return _Message(
            icon: Icons.sensors_off_rounded,
            text: widget.emptyMessage,
          );
        }
        return widget.builder(context, snapshot.data as T);
      },
    );
  }
}

class _Message extends StatelessWidget {
  const _Message({required this.icon, required this.text, this.action});

  final IconData icon;
  final String text;
  final Widget? action;

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: const EdgeInsets.all(24),
      child: Center(
        child: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            Icon(icon, size: 40, color: Theme.of(context).colorScheme.outline),
            const SizedBox(height: 8),
            Text(text, textAlign: TextAlign.center),
            ?action,
          ],
        ),
      ),
    );
  }
}
