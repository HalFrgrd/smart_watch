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
    unawaited(ble.refreshBatteryOptimizationStatus());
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
    final remS = s % 60;
    if (h < 24) return '${h}h ${m}m ${remS}s';
    final d = h ~/ 24;
    return '${d}d ${h % 24}h ${m}m ${remS}s';
  }

  Color _rssiColor(int? rssi) {
    if (rssi == null || rssi <= -120) return WatchTheme.textMuted;
    if (rssi >= -60) return WatchTheme.statusGreen;
    if (rssi >= -72) return WatchTheme.plotBlue;
    if (rssi >= -84) return WatchTheme.accentAmber;
    return WatchTheme.alertRed;
  }

  Future<void> _showConnectionParamsInfo() async {
    await showDialog<void>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Text('Connection Parameters'),
        content: const SingleChildScrollView(
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            mainAxisSize: MainAxisSize.min,
            children: [
              Text(
                'Connection Interval (ms)',
                style: TextStyle(fontWeight: FontWeight.w600),
              ),
              SizedBox(height: 2),
              Text(
                'How often the phone and watch radios wake to exchange BLE packets. Shorter intervals give faster response and higher sync speed; longer intervals save battery.',
                style: TextStyle(fontSize: 13.5, color: WatchTheme.textMuted),
              ),
              SizedBox(height: 12),
              Text(
                'Peripheral Latency',
                style: TextStyle(fontWeight: FontWeight.w600),
              ),
              SizedBox(height: 2),
              Text(
                'How many consecutive connection events the watch is allowed to skip when it has no data to send. A latency of 9 lets the watch sleep through 9 out of 10 intervals while idle (~0.45–0.6 s wakeup period).',
                style: TextStyle(fontSize: 13.5, color: WatchTheme.textMuted),
              ),
              SizedBox(height: 12),
              Text(
                'Power Gear',
                style: TextStyle(fontWeight: FontWeight.w600),
              ),
              SizedBox(height: 2),
              Text(
                'Fast Gear (USB Docked) requests 15–30 ms with latency 0 for maximum speed while charging. Low-Power Gear (Battery) switches to 45–60 ms with latency 9 and a 10 s supervision timeout for reliable battery life.',
                style: TextStyle(fontSize: 13.5, color: WatchTheme.textMuted),
              ),
            ],
          ),
        ),
        actions: [
          FilledButton.tonal(
            onPressed: () => Navigator.of(ctx).pop(),
            child: const Text('Got it'),
          ),
        ],
      ),
    );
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

  Widget _buildGattServiceTile(HasioGattServiceInfo svc) {
    return Theme(
      data: Theme.of(context).copyWith(dividerColor: Colors.transparent),
      child: ExpansionTile(
        tilePadding: const EdgeInsets.symmetric(horizontal: 18, vertical: 2),
        childrenPadding: const EdgeInsets.fromLTRB(28, 0, 18, 12),
        title: Text(
          svc.name,
          style: const TextStyle(
            fontSize: 15.5,
            fontWeight: FontWeight.w600,
            color: WatchTheme.textPrimary,
          ),
        ),
        subtitle: Padding(
          padding: const EdgeInsets.only(top: 2),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Text.rich(
                TextSpan(
                  children: [
                    const TextSpan(
                      text: 'UUID: ',
                      style: TextStyle(
                        fontSize: 13.5,
                        color: WatchTheme.textDim,
                      ),
                    ),
                    TextSpan(
                      text: svc.uuidDisplay,
                      style: const TextStyle(
                        fontSize: 13.5,
                        fontWeight: FontWeight.w500,
                        color: WatchTheme.textPrimary,
                      ),
                    ),
                  ],
                ),
                maxLines: 1,
                overflow: TextOverflow.ellipsis,
              ),
              const SizedBox(height: 1),
              Text(
                svc.isPrimary ? 'PRIMARY SERVICE' : 'SECONDARY SERVICE',
                style: const TextStyle(
                  fontSize: 12,
                  letterSpacing: 0.4,
                  fontWeight: FontWeight.w500,
                  color: WatchTheme.textDim,
                ),
              ),
            ],
          ),
        ),
        children: [
          if (svc.characteristics.isEmpty)
            const Align(
              alignment: Alignment.centerLeft,
              child: Text(
                'No characteristics',
                style: TextStyle(fontSize: 13.5, color: WatchTheme.textMuted),
              ),
            )
          else
            for (int i = 0; i < svc.characteristics.length; i++) ...[
              if (i > 0)
                const Padding(
                  padding: EdgeInsets.symmetric(vertical: 8),
                  child: Divider(height: 1),
                ),
              _buildGattCharItem(svc.characteristics[i]),
            ],
        ],
      ),
    );
  }

  Widget _buildGattCharItem(HasioGattCharInfo ch) {
    return SizedBox(
      width: double.infinity,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Text(
            ch.name,
            style: const TextStyle(
              fontSize: 14.5,
              fontWeight: FontWeight.w600,
              color: WatchTheme.textPrimary,
            ),
          ),
          const SizedBox(height: 2),
          Text.rich(
            TextSpan(
              children: [
                const TextSpan(
                  text: 'UUID: ',
                  style: TextStyle(fontSize: 13, color: WatchTheme.textDim),
                ),
                TextSpan(
                  text: ch.uuidDisplay,
                  style: const TextStyle(
                    fontSize: 13,
                    color: WatchTheme.textPrimary,
                  ),
                ),
              ],
            ),
            maxLines: 1,
            overflow: TextOverflow.ellipsis,
          ),
          const SizedBox(height: 1),
          Text.rich(
            TextSpan(
              children: [
                const TextSpan(
                  text: 'Properties: ',
                  style: TextStyle(fontSize: 13, color: WatchTheme.textDim),
                ),
                TextSpan(
                  text: ch.propertiesLabel,
                  style: const TextStyle(
                    fontSize: 13,
                    fontWeight: FontWeight.w500,
                    color: WatchTheme.textPrimary,
                  ),
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    return AnimatedBuilder(
      animation: ble,
      builder: (context, _) {
        final now = DateTime.now();
        final live = ble.live;
        final mac = ble.savedMacAddress ?? 'Not paired yet';
        final rssi = ble.currentRssiDbm;
        final rssiStats = ble.rssiSessionStats;
        final quality = ble.rssiQualityLabel;
        final gattServices = ble.discoveredServices;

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
            ? _formatDuration(now.difference(ble.lastConnectedAt!).inSeconds)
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

        final latestPower = ble.latestPowerSample;
        final latestSeg = ble.latestHssfSegment;
        final watchUptimeSec = latestPower != null
            ? (latestPower.tsMs ~/ 1000) +
                ((ble.isConnected &&
                        latestPower.utcMs != null &&
                        latestPower.utcMs! > 1700000000000)
                    ? now.difference(latestPower.dateTime).inSeconds.clamp(0, 86400)
                    : 0)
            : null;
        final watchUptimeStr = (latestPower != null && watchUptimeSec != null)
            ? 'Boot #${latestPower.bootId} · Up ${_formatDuration(watchUptimeSec)}'
            : (latestSeg != null ? 'Boot #${latestSeg.bootId}' : '--');
        final mirroredKb = (ble.hssfTotalBytes / 1024.0).toStringAsFixed(1);
        final flashStr = live != null
            ? '${live.fsUsedKb} KB on watch · $mirroredKb KB (${ble.hssfSegments.length} .hssf)'
            : (ble.hssfSegments.isNotEmpty
                ? '$mirroredKb KB mirrored (${ble.hssfSegments.length} .hssf)'
                : '--');

        return Scaffold(
          appBar: AppBar(title: const Text('Connection Settings')),
          body: ListView(
            padding: const EdgeInsets.fromLTRB(16, 4, 16, 28),
            children: [
              const SettingsSectionHeader('Device & Security'),
              SettingsGroupCard(
                child: Column(
                  children: [
                    const ListTile(
                      contentPadding: EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 2,
                      ),
                      leading: Icon(
                        Icons.watch_outlined,
                        color: WatchTheme.plotBlue,
                      ),
                      title: Text('Device Name'),
                      subtitle: Text(HasioUuids.watchDeviceName),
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
                              visualDensity: VisualDensity.compact,
                              icon: const Icon(Icons.copy_outlined, size: 22),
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
                  ],
                ),
              ),
              const SettingsSectionHeader('Connection Behaviour'),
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
                        'Keep watch linked via background service when app is closed',
                      ),
                      value: ble.autoReconnect,
                      onChanged: ble.setAutoReconnect,
                    ),
                    const Divider(indent: 18, endIndent: 18),
                    ListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 2,
                      ),
                      leading: Icon(
                        ble.ignoringBatteryOptimizations
                            ? Icons.battery_saver_outlined
                            : Icons.battery_alert_outlined,
                        color: ble.ignoringBatteryOptimizations
                            ? WatchTheme.statusGreen
                            : WatchTheme.accentAmber,
                      ),
                      title: const Text('Background Battery'),
                      subtitle: Text(
                        ble.ignoringBatteryOptimizations
                            ? 'Unrestricted · Android will not freeze watch BLE'
                            : 'Optimized · Tap to allow unrestricted background BLE',
                      ),
                      trailing: ble.ignoringBatteryOptimizations
                          ? const Icon(
                              Icons.check_circle_outline,
                              size: 20,
                              color: WatchTheme.statusGreen,
                            )
                          : const Icon(
                              Icons.open_in_new,
                              size: 18,
                              color: WatchTheme.textMuted,
                            ),
                      onTap: ble.ignoringBatteryOptimizations
                          ? null
                          : () async {
                              await ble.requestIgnoreBatteryOptimizations();
                            },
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
                              fontSize: 16,
                              fontWeight: FontWeight.w500,
                              color: WatchTheme.textPrimary,
                            ),
                          ),
                          const SizedBox(height: 4),
                          const Text(
                            'Automatically sync watch clock and flash logs while connected',
                            style: TextStyle(
                              fontSize: 13.5,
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
                      trailing: IconButton(
                        tooltip: 'About connection parameters',
                        visualDensity: VisualDensity.compact,
                        icon: const Icon(
                          Icons.info_outline,
                          size: 24,
                          color: WatchTheme.plotBlue,
                        ),
                        onPressed: _showConnectionParamsInfo,
                      ),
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
                        style: WatchTheme.monoValue(
                          fontSize: 14.5,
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
                        style: WatchTheme.monoValue(
                          fontSize: 14.5,
                          color: WatchTheme.textPrimary,
                        ),
                      ),
                    ),
                  ],
                ),
              ),
              if (gattServices.isNotEmpty) ...[
                SettingsSectionHeader(
                  'GATT Services (${gattServices.length})',
                ),
                SettingsGroupCard(
                  child: Column(
                    children: [
                      for (int i = 0; i < gattServices.length; i++) ...[
                        if (i > 0) const Divider(indent: 18, endIndent: 18),
                        _buildGattServiceTile(gattServices[i]),
                      ],
                    ],
                  ),
                ),
              ],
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
                      subtitle: Text(
                        watchUptimeStr,
                        style: WatchTheme.monoMicro(
                          fontSize: 13.5,
                          color: WatchTheme.textMuted,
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
                        Icons.sd_storage_outlined,
                        color: WatchTheme.textMuted,
                      ),
                      title: const Text('Flash Log Storage'),
                      subtitle: Text(flashStr),
                    ),
                  ],
                ),
              ),
              const SettingsSectionHeader('Pairing & Reset'),
              SettingsGroupCard(
                child: Column(
                  children: [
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
            ],
          ),
        );
      },
    );
  }
}
