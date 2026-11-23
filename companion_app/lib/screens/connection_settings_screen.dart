import 'dart:async';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import '../models/hasio_models.dart';
import '../services/hasio_ble_service.dart';
import '../theme/app_theme.dart';

class ConnectionSettingsScreen extends StatefulWidget {
  final HasioBleService ble;

  const ConnectionSettingsScreen({super.key, required this.ble});

  @override
  State<ConnectionSettingsScreen> createState() =>
      _ConnectionSettingsScreenState();
}

class _ConnectionSettingsScreenState extends State<ConnectionSettingsScreen> {
  Timer? _uptimeTicker;

  HasioBleService get ble => widget.ble;

  @override
  void initState() {
    super.initState();
    _uptimeTicker = Timer.periodic(const Duration(seconds: 1), (_) {
      if (mounted) setState(() {});
    });
  }

  @override
  void dispose() {
    _uptimeTicker?.cancel();
    super.dispose();
  }

  String _formatDuration(int totalSeconds) {
    final s = totalSeconds.clamp(0, 99999999);
    if (s < 60) return '${s}s';
    if (s < 3600) return '${s ~/ 60}m ${s % 60}s';
    final h = s ~/ 3600;
    final m = (s % 3600) ~/ 60;
    if (h < 24) return '${h}h ${m}m';
    final d = h ~/ 24;
    return '${d}d ${h % 24}h';
  }

  Color _rssiColor(int? rssi) {
    if (rssi == null || rssi <= -120) return WatchTheme.textMuted;
    if (rssi >= -60) return WatchTheme.statusGreen;
    if (rssi >= -72) return WatchTheme.plotBlue;
    if (rssi >= -84) return WatchTheme.accentAmber;
    return WatchTheme.alertRed;
  }

  Future<void> _confirmForgetWatch() async {
    final confirmed = await showDialog<bool>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Text('Forget Watch?'),
        content: const Text(
          'This disconnects, removes the Bluetooth bond on both devices, and clears the saved watch address. You will need to pair with a 6-digit PIN again.',
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.of(ctx).pop(false),
            child: const Text('Cancel'),
          ),
          FilledButton(
            style: FilledButton.styleFrom(
              backgroundColor: WatchTheme.alertRed,
              foregroundColor: Colors.white,
            ),
            onPressed: () => Navigator.of(ctx).pop(true),
            child: const Text('Forget'),
          ),
        ],
      ),
    );
    if (confirmed == true && mounted) {
      await ble.forgetSavedWatch();
      if (mounted) {
        ScaffoldMessenger.of(context).showSnackBar(
          const SnackBar(content: Text('Watch forgotten and unbonded.')),
        );
      }
    }
  }

  @override
  Widget build(BuildContext context) {
    return AnimatedBuilder(
      animation: ble,
      builder: (context, _) {
        final live = ble.live;
        final mac = ble.savedMacAddress ?? 'Not paired yet';
        final rssi = ble.currentRssiDbm;
        final rssiStats = ble.rssiSessionStats;
        final quality = ble.rssiQualityLabel;

        final securityTitle = ble.isBonding
            ? 'Pairing in progress...'
            : ble.isEncryptedBond
                ? 'Encrypted · AES-128-CCM'
                : ble.isConnected
                    ? 'Connected · Unbonded'
                    : 'Disconnected';
        final securitySub = ble.isEncryptedBond
            ? 'Authenticated 6-digit PIN bond (BLE Security L3/L4)'
            : ble.isBonding
                ? 'Enter the 6-digit PIN displayed on your watch'
                : 'Pair with a 6-digit PIN to encrypt notifications & logs';

        final linkUptimeStr = (ble.isConnected && ble.lastConnectedAt != null)
            ? _formatDuration(
                DateTime.now().difference(ble.lastConnectedAt!).inSeconds,
              )
            : '--';

        final connIntStr = (live != null && live.connIntervalMs > 0)
            ? '${live.connIntervalMs} ms · Latency ${live.connLatency}'
            : '--';
        final powerGearStr = (live != null && live.connIntervalMs > 0)
            ? (live.connLatency == 0
                ? 'Fast Gear (USB Docked)'
                : 'Low-Power Gear (Battery)')
            : '--';
        final mtuStr = ble.negotiatedMtu != null
            ? '${ble.negotiatedMtu} bytes'
            : '--';

        final rssiSummary = (ble.isConnected && rssi != null && rssi > -120)
            ? '$rssi dBm ($quality)'
            : '--';
        final rssiRangeSub = rssiStats != null
            ? 'Min ${rssiStats.min} · Avg ${rssiStats.avg} · Max ${rssiStats.max} dBm'
            : 'Sampling locally at 1 Hz (zero watch wakeups)';

        final watchUptimeStr = live != null
            ? 'Boot #${live.bootId} · Up ${_formatDuration(live.uptimeSec)}'
            : '--';
        final flashStr = live != null
            ? '${live.fsUsedKb} KB used · Next seq ${live.nextSeq}'
            : '--';

        return Scaffold(
          appBar: AppBar(title: const Text('Connection Settings')),
          body: ListView(
            padding: const EdgeInsets.fromLTRB(16, 4, 16, 28),
            children: [
              const SettingsSectionHeader('Device & Security'),
              SettingsGroupCard(
                child: Column(
                  children: [
                    ListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 2,
                      ),
                      leading: const Icon(
                        Icons.watch_outlined,
                        color: WatchTheme.plotBlue,
                      ),
                      title: const Text('Device Name'),
                      subtitle: const Text(HasioUuids.watchDeviceName),
                    ),
                    const Divider(indent: 18, endIndent: 18),
                    ListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 2,
                      ),
                      leading: const Icon(
                        Icons.perm_device_info_outlined,
                        color: WatchTheme.textMuted,
                      ),
                      title: const Text('MAC Address'),
                      subtitle: Text(mac),
                      trailing: ble.savedMacAddress != null
                          ? IconButton(
                              tooltip: 'Copy MAC address',
                              icon: const Icon(Icons.copy_outlined, size: 19),
                              onPressed: () {
                                Clipboard.setData(ClipboardData(text: mac));
                                ScaffoldMessenger.of(context).showSnackBar(
                                  SnackBar(
                                    content: Text('Copied $mac'),
                                    duration: const Duration(seconds: 2),
                                  ),
                                );
                              },
                            )
                          : null,
                    ),
                    const Divider(indent: 18, endIndent: 18),
                    ListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 2,
                      ),
                      leading: Icon(
                        ble.isEncryptedBond
                            ? Icons.verified_user_outlined
                            : Icons.lock_open_outlined,
                        color: ble.isEncryptedBond
                            ? WatchTheme.statusGreen
                            : WatchTheme.accentAmber,
                      ),
                      title: Text(securityTitle),
                      subtitle: Text(securitySub),
                    ),
                    const Divider(indent: 18, endIndent: 18),
                    ListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 2,
                      ),
                      leading: const Icon(
                        Icons.lock_reset_outlined,
                        color: WatchTheme.plotBlue,
                      ),
                      title: const Text('Re-Pair with 6-Digit PIN'),
                      subtitle: const Text(
                        'Clear saved bond & display a new 6-digit PIN on watch',
                      ),
                      trailing: OutlinedButton(
                        onPressed: ble.isConnected ? ble.rePairWithPin : null,
                        child: const Text('Re-Pair'),
                      ),
                    ),
                    if (ble.savedMacAddress != null) ...[
                      const Divider(indent: 18, endIndent: 18),
                      ListTile(
                        contentPadding: const EdgeInsets.symmetric(
                          horizontal: 18,
                          vertical: 2,
                        ),
                        leading: const Icon(
                          Icons.link_off_outlined,
                          color: WatchTheme.alertRed,
                        ),
                        title: const Text(
                          'Forget Watch',
                          style: TextStyle(color: WatchTheme.alertRed),
                        ),
                        subtitle: const Text(
                          'Remove saved address and Bluetooth bond',
                        ),
                        onTap: _confirmForgetWatch,
                      ),
                    ],
                  ],
                ),
              ),
              const SettingsSectionHeader('Connection Behavior'),
              SettingsGroupCard(
                child: Column(
                  children: [
                    SwitchListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 2,
                      ),
                      secondary: const Icon(
                        Icons.autorenew_outlined,
                        color: WatchTheme.plotBlue,
                      ),
                      title: const Text('Auto-reconnect in background'),
                      subtitle: const Text(
                        'Connect automatically when watch is in range',
                      ),
                      value: ble.autoReconnect,
                      onChanged: ble.setAutoReconnect,
                    ),
                    const Divider(indent: 18, endIndent: 18),
                    Padding(
                      padding: const EdgeInsets.fromLTRB(18, 12, 18, 14),
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          const Text(
                            'Periodic Auto-Sync (Time & Logs)',
                            style: TextStyle(
                              fontSize: 15,
                              fontWeight: FontWeight.w500,
                              color: WatchTheme.textPrimary,
                            ),
                          ),
                          const SizedBox(height: 4),
                          const Text(
                            'Automatically sync watch clock and flash logs while connected',
                            style: TextStyle(
                              fontSize: 12.5,
                              color: WatchTheme.textMuted,
                            ),
                          ),
                          const SizedBox(height: 12),
                          SizedBox(
                            width: double.infinity,
                            child: SegmentedButton<int>(
                              showSelectedIcon: false,
                              segments: const [
                                ButtonSegment(value: 15, label: Text('15m')),
                                ButtonSegment(value: 30, label: Text('30m')),
                                ButtonSegment(value: 60, label: Text('60m')),
                                ButtonSegment(value: 0, label: Text('Off')),
                              ],
                              selected: {ble.periodicSyncMinutes},
                              onSelectionChanged: (s) =>
                                  ble.setPeriodicSyncMinutes(s.first),
                            ),
                          ),
                        ],
                      ),
                    ),
                  ],
                ),
              ),
              const SettingsSectionHeader('Live BLE Link'),
              SettingsGroupCard(
                child: Column(
                  children: [
                    ListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 2,
                      ),
                      leading: Icon(
                        Icons.signal_cellular_alt,
                        color: _rssiColor(rssi),
                      ),
                      title: Text('Signal Strength · $rssiSummary'),
                      subtitle: Text(rssiRangeSub),
                    ),
                    const Divider(indent: 18, endIndent: 18),
                    ListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 2,
                      ),
                      leading: const Icon(
                        Icons.speed_outlined,
                        color: WatchTheme.textMuted,
                      ),
                      title: const Text('Connection Parameters'),
                      subtitle: Text('$connIntStr\n$powerGearStr'),
                      isThreeLine: true,
                    ),
                    const Divider(indent: 18, endIndent: 18),
                    ListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 2,
                      ),
                      leading: const Icon(
                        Icons.data_array_outlined,
                        color: WatchTheme.textMuted,
                      ),
                      title: const Text('Negotiated ATT MTU'),
                      trailing: Text(
                        mtuStr,
                        style: const TextStyle(
                          fontWeight: FontWeight.w600,
                          color: WatchTheme.textPrimary,
                        ),
                      ),
                    ),
                    const Divider(indent: 18, endIndent: 18),
                    ListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 2,
                      ),
                      leading: const Icon(
                        Icons.timer_outlined,
                        color: WatchTheme.textMuted,
                      ),
                      title: const Text('Session Uptime'),
                      subtitle: Text(
                        'Connections this app session: ${ble.sessionConnectCount}',
                      ),
                      trailing: Text(
                        linkUptimeStr,
                        style: const TextStyle(
                          fontWeight: FontWeight.w600,
                          color: WatchTheme.textPrimary,
                        ),
                      ),
                    ),
                    if (ble.discoveredServiceNames.isNotEmpty) ...[
                      const Divider(indent: 18, endIndent: 18),
                      Padding(
                        padding: const EdgeInsets.fromLTRB(18, 12, 18, 14),
                        child: Column(
                          crossAxisAlignment: CrossAxisAlignment.start,
                          children: [
                            Text(
                              'Discovered GATT Services (${ble.discoveredServiceNames.length})',
                              style: const TextStyle(
                                fontSize: 14,
                                fontWeight: FontWeight.w500,
                                color: WatchTheme.textPrimary,
                              ),
                            ),
                            const SizedBox(height: 8),
                            Wrap(
                              spacing: 6,
                              runSpacing: 6,
                              children: ble.discoveredServiceNames
                                  .map(
                                    (s) => Chip(
                                      label: Text(
                                        s,
                                        style: const TextStyle(fontSize: 12),
                                      ),
                                      visualDensity: VisualDensity.compact,
                                    ),
                                  )
                                  .toList(),
                            ),
                          ],
                        ),
                      ),
                    ],
                  ],
                ),
              ),
              const SettingsSectionHeader('Watch System'),
              SettingsGroupCard(
                child: Column(
                  children: [
                    ListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 2,
                      ),
                      leading: const Icon(
                        Icons.memory_outlined,
                        color: WatchTheme.textMuted,
                      ),
                      title: const Text('Watch Boot & Uptime'),
                      subtitle: Text(watchUptimeStr),
                    ),
                    const Divider(indent: 18, endIndent: 18),
                    ListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 2,
                      ),
                      leading: const Icon(
                        Icons.sd_storage_outlined,
                        color: WatchTheme.textMuted,
                      ),
                      title: const Text('Flash Log Storage'),
                      subtitle: Text(flashStr),
                    ),
                  ],
                ),
              ),
            ],
          ),
        );
      },
    );
  }
}
