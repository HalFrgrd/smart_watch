import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:intl/intl.dart';
import 'package:lucide_icons_flutter/lucide_icons.dart';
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
          color: WatchTheme.surface,
          padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 10),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              SingleChildScrollView(
                scrollDirection: Axis.horizontal,
                child: Row(
                  children: [
                    HardwareSegmentButton(
                      label: 'CTS SYNC',
                      icon: LucideIcons.clock,
                      onTap: widget.ble.syncTimeNow,
                    ),
                    const SizedBox(width: 6),
                    HardwareSegmentButton(
                      label: 'POLL SNAP',
                      icon: LucideIcons.activity,
                      onTap: widget.ble.requestTelemetrySnapshot,
                    ),
                    const SizedBox(width: 6),
                    HardwareSegmentButton(
                      label: 'FULL SYNC',
                      icon: LucideIcons.download,
                      onTap: () =>
                          widget.ble.syncLogsIncremental(fullResync: true),
                    ),
                    const SizedBox(width: 6),
                    HardwareSegmentButton(
                      label: 'COPY',
                      icon: LucideIcons.copy,
                      onTap: () {
                        final text = entries
                            .map((e) =>
                                '${DateFormat('HH:mm:ss.SSS').format(e.timestamp)} [${e.category}] ${e.message}')
                            .join('\n');
                        Clipboard.setData(ClipboardData(text: text));
                        ScaffoldMessenger.of(context).showSnackBar(
                          const SnackBar(
                            content: Text('COPIED BUS LOG TO CLIPBOARD'),
                          ),
                        );
                      },
                    ),
                    const SizedBox(width: 6),
                    HardwareSegmentButton(
                      label: 'CLEAR',
                      icon: LucideIcons.trash2,
                      onTap: widget.ble.clearDebugLogs,
                    ),
                  ],
                ),
              ),
              const SizedBox(height: 8),
              SingleChildScrollView(
                scrollDirection: Axis.horizontal,
                child: Row(
                  children: [
                    for (int i = 0; i < _categories.length; i++) ...[
                      if (i > 0) const SizedBox(width: 6),
                      HardwareSegmentButton(
                        label: _categories[i],
                        selected: _filter == _categories[i],
                        padding: const EdgeInsets.symmetric(
                          horizontal: 10,
                          vertical: 6,
                        ),
                        onTap: () => setState(() => _filter = _categories[i]),
                      ),
                    ],
                  ],
                ),
              ),
            ],
          ),
        ),
        const Divider(height: 1),
        Expanded(
          child: entries.isEmpty
              ? Center(
                  child: Text(
                    'NO BUS EVENTS RECORDED',
                    style: WatchTheme.label(fontSize: 15),
                  ),
                )
              : ListView.separated(
                  padding: const EdgeInsets.all(14),
                  itemCount: entries.length,
                  separatorBuilder: (_, __) => const SizedBox(height: 8),
                  itemBuilder: (context, idx) {
                    final e = entries[idx];
                    final ts = DateFormat('HH:mm:ss.SSS').format(e.timestamp);
                    final isErr = e.category == 'ERR';
                    final isTx = e.category == 'CMD' ||
                        e.category == 'CTS' ||
                        e.category == 'SYNC';
                    final tagColor = isErr
                        ? WatchTheme.alertRed
                        : (isTx
                            ? WatchTheme.plotBlue
                            : WatchTheme.textMuted);

                    return FlatTile(
                      padding: const EdgeInsets.symmetric(
                        horizontal: 12,
                        vertical: 10,
                      ),
                      borderColor:
                          isErr ? WatchTheme.alertRed : WatchTheme.border,
                      child: Row(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          Text(
                            ts,
                            style: WatchTheme.monoMicro(
                              fontSize: 13.5,
                              color: WatchTheme.textMuted,
                              letterSpacing: 0.1,
                            ),
                          ),
                          const SizedBox(width: 8),
                          Container(
                            padding: const EdgeInsets.symmetric(
                              horizontal: 6,
                              vertical: 2,
                            ),
                            decoration: BoxDecoration(
                              color: WatchTheme.surfaceSubtle,
                              borderRadius: BorderRadius.circular(4),
                              border: Border.all(
                                color: isErr
                                    ? WatchTheme.alertRed
                                    : WatchTheme.border,
                                width: 1,
                              ),
                            ),
                            child: Text(
                              e.category,
                              style: WatchTheme.monoMicro(
                                fontSize: 12.5,
                                fontWeight: FontWeight.w700,
                                color: tagColor,
                              ),
                            ),
                          ),
                          const SizedBox(width: 10),
                          Expanded(
                            child: Text(
                              e.message,
                              style: WatchTheme.monoMicro(
                                fontSize: 14,
                                color: isErr
                                    ? WatchTheme.alertRed
                                    : WatchTheme.textPrimary,
                                letterSpacing: 0.1,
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
