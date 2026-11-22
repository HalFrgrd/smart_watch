import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:intl/intl.dart';
import '../services/hasio_ble_service.dart';

class DebugLogScreen extends StatefulWidget {
  final HasioBleService ble;

  const DebugLogScreen({super.key, required this.ble});

  @override
  State<DebugLogScreen> createState() => _DebugLogScreenState();
}

class _DebugLogScreenState extends State<DebugLogScreen> {
  String _filter = 'ALL';
  static const List<String> _categories = [
    'ALL',
    'BLE',
    'CTS',
    'SYNC',
    'CMD',
    'TELEM',
    'ERR',
  ];

  @override
  Widget build(BuildContext context) {
    final entries = widget.ble.debugLogs
        .where((e) => _filter == 'ALL' || e.category == _filter)
        .toList();

    return Column(
      children: [
        Container(
          padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 8),
          color: Colors.white.withValues(alpha: 0.04),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              SingleChildScrollView(
                scrollDirection: Axis.horizontal,
                child: Row(
                  children: [
                    FilledButton.tonalIcon(
                      onPressed: widget.ble.syncTimeNow,
                      icon: const Icon(Icons.access_time, size: 16),
                      label: const Text('Sync CTS Time'),
                    ),
                    const SizedBox(width: 8),
                    FilledButton.tonalIcon(
                      onPressed: widget.ble.requestTelemetrySnapshot,
                      icon: const Icon(Icons.analytics_outlined, size: 16),
                      label: const Text('Poll Snapshot'),
                    ),
                    const SizedBox(width: 8),
                    FilledButton.tonalIcon(
                      onPressed: () =>
                          widget.ble.syncLogsIncremental(fullResync: true),
                      icon: const Icon(Icons.cloud_download_outlined, size: 16),
                      label: const Text('Full Log Sync'),
                    ),
                    const SizedBox(width: 8),
                    OutlinedButton.icon(
                      onPressed: () {
                        final text = entries
                            .map((e) =>
                                '${DateFormat('HH:mm:ss.SSS').format(e.timestamp)} [${e.category}] ${e.message}')
                            .join('\n');
                        Clipboard.setData(ClipboardData(text: text));
                        ScaffoldMessenger.of(context).showSnackBar(
                          const SnackBar(
                            content: Text('Copied debug logs to clipboard'),
                          ),
                        );
                      },
                      icon: const Icon(Icons.copy, size: 16),
                      label: const Text('Copy'),
                    ),
                    const SizedBox(width: 8),
                    OutlinedButton.icon(
                      onPressed: widget.ble.clearDebugLogs,
                      icon: const Icon(Icons.delete_outline, size: 16),
                      label: const Text('Clear'),
                    ),
                  ],
                ),
              ),
              const SizedBox(height: 8),
              Wrap(
                spacing: 6,
                children: _categories.map((cat) {
                  return ChoiceChip(
                    label: Text(cat, style: const TextStyle(fontSize: 11.5)),
                    selected: _filter == cat,
                    visualDensity: VisualDensity.compact,
                    onSelected: (_) => setState(() => _filter = cat),
                  );
                }).toList(),
              ),
            ],
          ),
        ),
        Expanded(
          child: entries.isEmpty
              ? const Center(child: Text('No debug log entries yet.'))
              : ListView.separated(
                  padding: const EdgeInsets.all(12),
                  itemCount: entries.length,
                  separatorBuilder: (_, __) => const Divider(height: 8),
                  itemBuilder: (context, idx) {
                    final e = entries[idx];
                    final ts = DateFormat('HH:mm:ss.SSS').format(e.timestamp);
                    final catColor = switch (e.category) {
                      'ERR' => const Color(0xFFEF4444),
                      'CTS' => const Color(0xFF22C55E),
                      'SYNC' => const Color(0xFFA855F7),
                      'CMD' => const Color(0xFFEAB308),
                      _ => const Color(0xFF38BDF8),
                    };
                    return Row(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        Text(
                          '$ts ',
                          style: const TextStyle(
                            fontFamily: 'monospace',
                            fontSize: 11.5,
                            color: Colors.white54,
                          ),
                        ),
                        Container(
                          padding: const EdgeInsets.symmetric(
                            horizontal: 5,
                            vertical: 1,
                          ),
                          margin: const EdgeInsets.only(right: 8),
                          decoration: BoxDecoration(
                            color: catColor.withValues(alpha: 0.18),
                            borderRadius: BorderRadius.circular(4),
                          ),
                          child: Text(
                            e.category,
                            style: TextStyle(
                              fontFamily: 'monospace',
                              fontSize: 10.5,
                              fontWeight: FontWeight.bold,
                              color: catColor,
                            ),
                          ),
                        ),
                        Expanded(
                          child: Text(
                            e.message,
                            style: const TextStyle(
                              fontFamily: 'monospace',
                              fontSize: 12,
                            ),
                          ),
                        ),
                      ],
                    );
                  },
                ),
        ),
      ],
    );
  }
}
