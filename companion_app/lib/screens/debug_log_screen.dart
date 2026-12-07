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
        Container(
          width: double.infinity,
          decoration: const BoxDecoration(
            color: WatchTheme.bg,
            border: Border(bottom: BorderSide(color: WatchTheme.border)),
          ),
          padding: const EdgeInsets.fromLTRB(16, 8, 16, 10),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Row(
                children: [
                  OutlinedButton.icon(
                    style: OutlinedButton.styleFrom(
                      visualDensity: VisualDensity.compact,
                    ),
                    onPressed: () {
                      final text = entries
                          .map((e) =>
                              '${DateFormat('yyyy-MM-dd HH:mm:ss.SSS').format(e.timestamp)} [${e.category}] ${e.message}')
                          .join('\n');
                      Clipboard.setData(ClipboardData(text: text));
                      ScaffoldMessenger.of(context).showSnackBar(
                        SnackBar(
                          content: Text(
                            'Copied ${entries.length} log entries to clipboard',
                          ),
                        ),
                      );
                    },
                    icon: const Icon(Icons.copy, size: 16),
                    label: const Text('Copy'),
                  ),
                  const SizedBox(width: 8),
                  OutlinedButton.icon(
                    style: OutlinedButton.styleFrom(
                      visualDensity: VisualDensity.compact,
                    ),
                    onPressed: widget.ble.clearDebugLogs,
                    icon: const Icon(Icons.delete_outline, size: 17),
                    label: const Text('Clear'),
                  ),
                  const Spacer(),
                  Text(
                    '${entries.length} events',
                    style: WatchTheme.monoMicro(
                      fontSize: 12,
                      color: WatchTheme.textMuted,
                      monospace: true,
                    ),
                  ),
                ],
              ),
              const SizedBox(height: 8),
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
                    final ts = DateFormat('MM-dd HH:mm:ss.SSS').format(e.timestamp);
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
