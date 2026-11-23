import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:intl/intl.dart';
import '../services/hasio_ble_service.dart';
import '../theme/app_theme.dart';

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
    'MEDIA',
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
        Padding(
          padding: const EdgeInsets.fromLTRB(16, 8, 16, 8),
          child: SettingsGroupCard(
            padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 12),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                SingleChildScrollView(
                  scrollDirection: Axis.horizontal,
                  child: Row(
                    children: [
                      FilledButton.tonalIcon(
                        onPressed: widget.ble.syncTimeNow,
                        icon: const Icon(Icons.schedule, size: 18),
                        label: const Text('Sync CTS'),
                      ),
                      const SizedBox(width: 8),
                      FilledButton.tonalIcon(
                        onPressed: () =>
                            widget.ble.syncLogsIncremental(fullResync: true),
                        icon: const Icon(Icons.download, size: 18),
                        label: const Text('Full Sync'),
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
                              content: Text('Copied log to clipboard'),
                            ),
                          );
                        },
                        icon: const Icon(Icons.copy, size: 17),
                        label: const Text('Copy'),
                      ),
                      const SizedBox(width: 8),
                      OutlinedButton.icon(
                        onPressed: widget.ble.clearDebugLogs,
                        icon: const Icon(Icons.delete_outline, size: 18),
                        label: const Text('Clear'),
                      ),
                    ],
                  ),
                ),
                const SizedBox(height: 10),
                SingleChildScrollView(
                  scrollDirection: Axis.horizontal,
                  child: Row(
                    children: [
                      for (int i = 0; i < _categories.length; i++) ...[
                        if (i > 0) const SizedBox(width: 6),
                        ChoiceChip(
                          label: Text(
                            _categories[i] == 'ALL' ? 'All' : _categories[i],
                          ),
                          selected: _filter == _categories[i],
                          showCheckmark: false,
                          onSelected: (_) =>
                              setState(() => _filter = _categories[i]),
                        ),
                      ],
                    ],
                  ),
                ),
              ],
            ),
          ),
        ),
        Expanded(
          child: entries.isEmpty
              ? Center(
                  child: Text(
                    'No log events recorded',
                    style: WatchTheme.label(fontSize: 15),
                  ),
                )
              : ListView.builder(
                  padding: const EdgeInsets.fromLTRB(16, 4, 16, 20),
                  itemCount: entries.length,
                  itemBuilder: (context, idx) {
                    final e = entries[idx];
                    final ts = DateFormat('HH:mm:ss.SSS').format(e.timestamp);
                    final isErr = e.category == 'ERR';
                    final isTx = e.category == 'CMD' ||
                        e.category == 'CTS' ||
                        e.category == 'SYNC' ||
                        e.category == 'MEDIA';
                    final tagColor = isErr
                        ? WatchTheme.alertRed
                        : (isTx
                            ? WatchTheme.plotBlue
                            : WatchTheme.textMuted);

                    return Padding(
                      padding: const EdgeInsets.symmetric(vertical: 4),
                      child: Row(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          Text(
                            '$ts ',
                            style: WatchTheme.monoMicro(
                              fontSize: 12.5,
                              color: WatchTheme.textMuted,
                              monospace: true,
                            ),
                          ),
                          Text(
                            '[${e.category}] ',
                            style: WatchTheme.monoMicro(
                              fontSize: 12.5,
                              fontWeight: FontWeight.w700,
                              color: tagColor,
                              monospace: true,
                            ),
                          ),
                          Expanded(
                            child: Text(
                              e.message,
                              style: WatchTheme.monoMicro(
                                fontSize: 13.5,
                                color: isErr
                                    ? WatchTheme.alertRed
                                    : WatchTheme.textPrimary,
                              ),
                            ),
                          ),
                        ],
                      ),
                    );
                  },
                ),
        ),
      ],
    );
  }
}
