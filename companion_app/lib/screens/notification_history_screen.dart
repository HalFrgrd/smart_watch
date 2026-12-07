import 'dart:async';
import 'package:flutter/material.dart';
import 'package:intl/intl.dart';
import '../models/hasio_models.dart';
import '../services/hasio_ble_service.dart';
import '../theme/app_theme.dart';

class NotificationHistoryScreen extends StatefulWidget {
  final HasioBleService ble;

  const NotificationHistoryScreen({super.key, required this.ble});

  @override
  State<NotificationHistoryScreen> createState() =>
      _NotificationHistoryScreenState();
}

class _NotificationHistoryScreenState extends State<NotificationHistoryScreen> {
  Timer? _ageTicker;

  HasioBleService get ble => widget.ble;

  @override
  void initState() {
    super.initState();
    _ageTicker = Timer.periodic(const Duration(seconds: 10), (_) {
      if (mounted) setState(() {});
    });
  }

  @override
  void dispose() {
    _ageTicker?.cancel();
    super.dispose();
  }

  String _formatAge(DateTime ts) {
    final sec = DateTime.now().difference(ts).inSeconds.clamp(0, 3600);
    if (sec < 60) return '${sec}s ago';
    return '${sec ~/ 60}m ago';
  }

  Widget _buildLeadingIcon(HasioSentNotification item) {
    if (item.packageName != null) {
      for (final app in ble.installedNotifApps) {
        if (app.packageName == item.packageName &&
            app.iconBytes != null &&
            app.iconBytes!.isNotEmpty) {
          return ClipRRect(
            borderRadius: BorderRadius.circular(10),
            child: Image.memory(
              app.iconBytes!,
              width: 38,
              height: 38,
              fit: BoxFit.cover,
              gaplessPlayback: true,
            ),
          );
        }
      }
    }
    return CircleAvatar(
      radius: 19,
      backgroundColor: item.urgent
          ? const Color(0xFFFCE8E6)
          : const Color(0xFFD3E3FD),
      foregroundColor: item.urgent
          ? WatchTheme.alertRed
          : WatchTheme.plotBlue,
      child: Icon(
        item.urgent
            ? Icons.call_outlined
            : item.silent
                ? Icons.bedtime_outlined
                : Icons.notifications_outlined,
        size: 20,
      ),
    );
  }

  Future<void> _resend(HasioSentNotification item) async {
    await ble.resendNotification(item);
    if (!mounted) return;
    ScaffoldMessenger.of(context).showSnackBar(
      SnackBar(
        content: Text('Resent "${item.title}" to watch'),
        duration: const Duration(seconds: 2),
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    return AnimatedBuilder(
      animation: ble,
      builder: (context, _) {
        final items = ble.recentSentNotifications;

        return Scaffold(
          appBar: AppBar(
            title: const Text('Notification History'),
            actions: [
              if (items.isNotEmpty)
                TextButton(
                  onPressed: ble.clearSentNotifications,
                  child: const Text('Clear'),
                ),
            ],
          ),
          body: items.isEmpty
              ? const Center(
                  child: Padding(
                    padding: EdgeInsets.all(32),
                    child: Column(
                      mainAxisSize: MainAxisSize.min,
                      children: [
                        Icon(
                          Icons.history_outlined,
                          size: 42,
                          color: WatchTheme.textMuted,
                        ),
                        SizedBox(height: 12),
                        Text(
                          'No notifications sent in the last 30 minutes',
                          textAlign: TextAlign.center,
                          style: TextStyle(
                            fontSize: 15,
                            fontWeight: FontWeight.w500,
                            color: WatchTheme.textPrimary,
                          ),
                        ),
                        SizedBox(height: 6),
                        Text(
                          'Notifications forwarded to your watch are kept here for 30 minutes so you can resend them.',
                          textAlign: TextAlign.center,
                          style: TextStyle(
                            fontSize: 13,
                            color: WatchTheme.textMuted,
                          ),
                        ),
                      ],
                    ),
                  ),
                )
              : ListView(
                  padding: const EdgeInsets.fromLTRB(16, 4, 16, 28),
                  children: [
                    SettingsSectionHeader(
                      'Last 30 Minutes (${items.length})',
                    ),
                    SettingsGroupCard(
                      child: Column(
                        children: [
                          for (int i = 0; i < items.length; i++) ...[
                            if (i > 0)
                              const Divider(indent: 18, endIndent: 18),
                            _buildItemRow(items[i]),
                          ],
                        ],
                      ),
                    ),
                  ],
                ),
        );
      },
    );
  }

  Widget _buildItemRow(HasioSentNotification item) {
    final timeStr = DateFormat('HH:mm:ss').format(item.timestamp);
    final ageStr = _formatAge(item.timestamp);
    final metaParts = <String>[
      item.source,
      '$timeStr ($ageStr)',
      if (item.urgent) 'Urgent',
      if (item.silent) 'Silent',
    ];

    return Padding(
      padding: const EdgeInsets.fromLTRB(16, 12, 14, 12),
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Padding(
            padding: const EdgeInsets.only(top: 2),
            child: _buildLeadingIcon(item),
          ),
          const SizedBox(width: 12),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(
                  metaParts.join(' · '),
                  style: const TextStyle(
                    fontSize: 12.5,
                    color: WatchTheme.textDim,
                  ),
                ),
                const SizedBox(height: 2),
                Text(
                  item.title,
                  style: const TextStyle(
                    fontSize: 15,
                    fontWeight: FontWeight.w600,
                    color: WatchTheme.textPrimary,
                  ),
                ),
                if (item.body.isNotEmpty) ...[
                  const SizedBox(height: 3),
                  Text(
                    item.body,
                    maxLines: 4,
                    overflow: TextOverflow.ellipsis,
                    style: const TextStyle(
                      fontSize: 13.5,
                      color: WatchTheme.textMuted,
                    ),
                  ),
                ],
              ],
            ),
          ),
          const SizedBox(width: 8),
          FilledButton.tonalIcon(
            onPressed: ble.isConnected ? () => _resend(item) : null,
            icon: const Icon(Icons.send_outlined, size: 16),
            label: const Text('Resend'),
          ),
        ],
      ),
    );
  }
}
