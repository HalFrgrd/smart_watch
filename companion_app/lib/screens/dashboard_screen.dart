import 'dart:async';
import 'dart:math' as math;
import 'dart:typed_data';
import 'package:fl_chart/fl_chart.dart';
import 'package:flutter/material.dart';
import 'package:intl/intl.dart';
import '../models/hasio_models.dart';
import '../services/hasio_ble_service.dart';
import '../services/hasio_weather_service.dart';
import '../theme/app_theme.dart';
import 'connection_settings_screen.dart';
import 'notification_history_screen.dart';
import 'notification_settings_screen.dart';
import 'weather_settings_screen.dart';

class DashboardScreen extends StatefulWidget {
  final HasioBleService ble;
  final HasioWeatherService weather;

  const DashboardScreen({
    super.key,
    required this.ble,
    required this.weather,
  });

  @override
  State<DashboardScreen> createState() => _DashboardScreenState();
}

class _DashboardScreenState extends State<DashboardScreen> {
  Timer? _clockTicker;
  int? _selectedRadarIdx; // null = pinned to most recent radar image

  HasioBleService get ble => widget.ble;
  HasioWeatherService get weather => widget.weather;

  @override
  void initState() {
    super.initState();
    _clockTicker = Timer.periodic(const Duration(seconds: 1), (_) {
      if (!ble.notifListenerGranted) {
        ble.refreshNotifListenerStatus();
      }
      if (!weather.locationAlways) {
        weather.refreshLocationPermissionStatus();
      }
      if (mounted) setState(() {});
    });
  }

  @override
  void dispose() {
    _clockTicker?.cancel();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final live = ble.live;
    final discharge24h = ble.computeDischargeStats(const Duration(hours: 24));

    return ListView(
      padding: const EdgeInsets.fromLTRB(16, 4, 16, 24),
      children: [
        const SettingsSectionHeader('Bluetooth & Connection'),
        _buildConnectionCard(context, live),
        const SettingsSectionHeader('Time Sync'),
        _buildClockCtsSyncCard(context, live),
        const SettingsSectionHeader('Notifications'),
        _buildNotificationsCard(context),
        const SettingsSectionHeader('Weather'),
        _buildWeatherCard(context),
        const SettingsSectionHeader('Battery & Power'),
        _buildBatteryPowerCard(context, live, discharge24h),
        const SettingsSectionHeader('Sensors & Storage'),
        _buildLiveSensorsCard(context, live),
        const SettingsSectionHeader('Find My Watch'),
        _buildTransducerCard(context, live),
      ],
    );
  }

  Widget _buildConnectionCard(BuildContext context, HasioLiveTelemetry? live) {
    final (stageLabel, stageColor) = switch (ble.stage) {
      HasioConnectionStage.connected => ble.isBonding
          ? ('Pairing — Enter 6-digit PIN from watch...', WatchTheme.accentAmber)
          : ble.isEncryptedBond
              ? ('Connected · Encrypted & Bonded', WatchTheme.statusGreen)
              : ('Connected', WatchTheme.statusGreen),
      HasioConnectionStage.autoReconnecting => (
        'Auto-reconnecting...',
        WatchTheme.accentAmber,
      ),
      HasioConnectionStage.scanning => ('Scanning...', WatchTheme.accentAmber),
      HasioConnectionStage.connecting => (
        'Connecting...',
        WatchTheme.accentAmber,
      ),
      HasioConnectionStage.disconnected => (
        'Disconnected',
        WatchTheme.alertRed,
      ),
    };

    final rssiDbm = ble.currentRssiDbm;
    final rssiVal = (ble.isConnected && rssiDbm != null && rssiDbm > -120)
        ? '$rssiDbm dBm'
        : '-- dBm';
    final qualityVal = ble.rssiQualityLabel;
    final qualityColor = (ble.isConnected && rssiDbm != null && rssiDbm > -120)
        ? (rssiDbm >= -60
            ? WatchTheme.statusGreen
            : rssiDbm >= -72
                ? WatchTheme.plotBlue
                : rssiDbm >= -84
                    ? WatchTheme.accentAmber
                    : WatchTheme.alertRed)
        : WatchTheme.textPrimary;
    final intervalVal = (live != null && live.connIntervalMs > 0)
        ? '${live.connIntervalMs} ms'
        : '-- ms';
    final syncFreqSummary = ble.periodicSyncMinutes > 0
        ? 'Sync ${ble.periodicSyncMinutes}m'
        : 'Manual sync';
    final connSettingsSummary =
        '${ble.autoReconnect ? 'Auto-reconnect on' : 'Auto-reconnect off'} · $syncFreqSummary';

    return SettingsGroupCard(
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          ListTile(
            contentPadding: const EdgeInsets.symmetric(
              horizontal: 18,
              vertical: 6,
            ),
            leading: CircleAvatar(
              backgroundColor: ble.isConnected
                  ? const Color(0xFFD3E3FD)
                  : WatchTheme.surfaceSubtle,
              foregroundColor: ble.isConnected
                  ? WatchTheme.plotBlue
                  : WatchTheme.textMuted,
              child: Icon(
                ble.isConnected
                    ? Icons.bluetooth_connected
                    : Icons.bluetooth_disabled,
              ),
            ),
            title: const Text(HasioUuids.watchDeviceName),
            subtitle: Text(
              stageLabel,
              style: TextStyle(
                color: stageColor,
                fontWeight: FontWeight.w500,
              ),
            ),
            trailing: ble.isConnected
                ? OutlinedButton(
                    onPressed: ble.disconnect,
                    child: const Text('Disconnect'),
                  )
                : ble.isConnecting
                    ? OutlinedButton(
                        onPressed: ble.cancelConnection,
                        child: const Text('Cancel'),
                      )
                    : FilledButton(
                        onPressed: ble.startScanOrAutoConnect,
                        child: const Text('Connect'),
                      ),
          ),
          const Divider(indent: 18, endIndent: 18),
          Padding(
            padding: const EdgeInsets.symmetric(horizontal: 18, vertical: 14),
            child: Row(
              children: [
                Expanded(
                  child: _buildSubMetric('RSSI', rssiVal),
                ),
                Expanded(
                  child: _buildSubMetric(
                    'Signal Quality',
                    qualityVal,
                    valueColor: qualityColor,
                  ),
                ),
                Expanded(
                  child: _buildSubMetric('Interval', intervalVal),
                ),
              ],
            ),
          ),
          if (ble.rssiHistory.length >= 2) ...[
            Padding(
              padding: const EdgeInsets.fromLTRB(18, 0, 18, 14),
              child: _buildInlineRssiChart(context),
            ),
          ],
          const Divider(indent: 18, endIndent: 18),
          ListTile(
            contentPadding: const EdgeInsets.symmetric(
              horizontal: 18,
              vertical: 2,
            ),
            leading: const CircleAvatar(
              backgroundColor: WatchTheme.surfaceSubtle,
              foregroundColor: WatchTheme.textMuted,
              child: Icon(Icons.settings_bluetooth_outlined),
            ),
            title: const Text('Connection Settings'),
            subtitle: Text(connSettingsSummary),
            trailing: const Icon(Icons.chevron_right),
            onTap: () {
              Navigator.of(context).push(
                MaterialPageRoute<void>(
                  builder: (_) => ConnectionSettingsScreen(ble: ble),
                ),
              );
            },
          ),
        ],
      ),
    );
  }

  String _formatAgo(DateTime now, DateTime past) {
    final sec = now.difference(past).inSeconds.clamp(0, 9999999);
    if (sec < 60) {
      return '${sec}s ago';
    } else if (sec < 3600) {
      return '${sec ~/ 60}m ${sec % 60}s ago';
    } else {
      final min = sec ~/ 60;
      return '${min ~/ 60}h ${min % 60}m ago';
    }
  }

  static const List<({int minutes, String label})> _clockScheduleOptions = [
    (minutes: 5, label: '5 min'),
    (minutes: 15, label: '15 min'),
    (minutes: 60, label: 'Hourly'),
    (minutes: 360, label: '6 Hourly'),
    (minutes: 0, label: 'Never'),
  ];

  String _formatClockOffsetVal(double errSec, {double? uncertaintyMs}) {
    final absMs = errSec.abs() * 1000.0;
    final sign = errSec > 0.00005 ? '+' : (errSec < -0.00005 ? '-' : '');
    final uncSuffix = (uncertaintyMs != null && absMs < 1000.0)
        ? ' ±${uncertaintyMs.toStringAsFixed(1)}'
        : '';
    if (absMs < 1000.0) {
      return '$sign${absMs.toStringAsFixed(1)}$uncSuffix ms';
    }
    if (errSec.abs() < 10.0) {
      return '$sign${errSec.abs().toStringAsFixed(2)} s';
    }
    return '$sign${errSec.abs().toStringAsFixed(1)} s';
  }

  Widget _buildClockCtsSyncCard(
    BuildContext context,
    HasioLiveTelemetry? live,
  ) {
    final now = DateTime.now();
    final lastPt =
        ble.clockErrorHistory.isNotEmpty ? ble.clockErrorHistory.last : null;
    final displayErrSec = ble.lastClockErrorSec ?? lastPt?.errorSec;
    final rttMs = ble.lastClockRttMs ?? lastPt?.rttMs;
    final uncMs = ble.lastClockUncertaintyMs ?? lastPt?.uncertaintyMs;
    final bHit = ble.lastClockBoundaryHit ?? lastPt?.boundaryHit;
    final ciMs = ble.lastClockConnIntervalMs ??
        ((live != null && live.connIntervalMs > 0)
            ? live.connIntervalMs.toDouble()
            : null);

    String errStr = '--';
    Color errColor = WatchTheme.textPrimary;
    if (displayErrSec != null) {
      errStr = _formatClockOffsetVal(displayErrSec, uncertaintyMs: uncMs);
      if (displayErrSec.abs() > 0.5) {
        errColor = WatchTheme.alertRed;
      } else if (displayErrSec.abs() <= 0.015) {
        errColor = WatchTheme.statusGreen;
      }
    }

    String rttStr = '--';
    if (rttMs != null) {
      rttStr = '${rttMs.toStringAsFixed(1)} ms';
    }

    final checkTime = ble.lastClockMeasuredAt ?? ble.lastCtsSync;
    final sinceCheckStr =
        checkTime != null ? _formatAgo(now, checkTime) : 'Not measured';
    final busy = ble.timeSyncInFlight;
    final stateSubtitle = switch (ble.timeSyncState) {
      HasioTimeSyncState.lockingPhase => 'Locking connection interval phase...',
      HasioTimeSyncState.probingCutoff =>
        'Sending 8-packet cutoff probe burst...',
      HasioTimeSyncState.awaitingReport =>
        'Awaiting pre-event watch report...',
      HasioTimeSyncState.committing => 'Committing relative delta...',
      HasioTimeSyncState.idle =>
        '${ble.lastCtsSync != null ? "Synced ${_formatAgo(now, ble.lastCtsSync!)}" : "Checked $sinceCheckStr"}'
            '${ciMs != null ? " · CI ${ciMs.toStringAsFixed(1)} ms" : ""}'
            '${bHit != null ? (bHit ? " · Boundary lock" : " · Single-CI") : ""}',
    };

    final validMeasureVal = _clockScheduleOptions
            .any((o) => o.minutes == ble.autoMeasureMinutes)
        ? ble.autoMeasureMinutes
        : 15;
    final validSyncVal =
        _clockScheduleOptions.any((o) => o.minutes == ble.autoSyncMinutes)
            ? ble.autoSyncMinutes
            : 60;

    return SettingsGroupCard(
      child: Column(
        children: [
          ListTile(
            contentPadding: const EdgeInsets.symmetric(
              horizontal: 18,
              vertical: 4,
            ),
            leading: CircleAvatar(
              backgroundColor: const Color(0xFFD3E3FD),
              foregroundColor: WatchTheme.plotBlue,
              child: busy
                  ? const SizedBox(
                      width: 18,
                      height: 18,
                      child: CircularProgressIndicator(strokeWidth: 2.2),
                    )
                  : const Icon(Icons.schedule),
            ),
            title: const Text('Precision Time Sync'),
            subtitle: Text(stateSubtitle),
          ),
          Padding(
            padding: const EdgeInsets.fromLTRB(18, 0, 18, 12),
            child: Row(
              children: [
                Expanded(
                  child: OutlinedButton.icon(
                    onPressed: (!ble.isConnected || busy)
                        ? null
                        : ble.measureClockOffsetOnly,
                    icon: const Icon(Icons.straighten, size: 17),
                    label: const Text('Measure'),
                  ),
                ),
                const SizedBox(width: 10),
                Expanded(
                  child: FilledButton.tonalIcon(
                    onPressed:
                        (!ble.isConnected || busy) ? null : ble.syncTimeNow,
                    icon: const Icon(Icons.sync, size: 18),
                    label: const Text('Sync Clock'),
                  ),
                ),
              ],
            ),
          ),
          const Divider(indent: 18, endIndent: 18),
          Padding(
            padding: const EdgeInsets.symmetric(horizontal: 18, vertical: 14),
            child: Row(
              children: [
                Expanded(
                  flex: 4,
                  child: _buildSubMetric(
                    'Clock Offset (±1σ)',
                    errStr,
                    valueColor: errColor,
                  ),
                ),
                Expanded(
                  flex: 3,
                  child: _buildSubMetric(
                    'Round-Trip (RTT)',
                    rttStr,
                  ),
                ),
                Expanded(
                  flex: 3,
                  child: _buildSubMetric('Last Checked', sinceCheckStr),
                ),
              ],
            ),
          ),
          if (ble.clockErrorHistory.length >= 2)
            Padding(
              padding: const EdgeInsets.fromLTRB(18, 0, 18, 12),
              child: _buildInlineClockErrorChart(context),
            )
          else
            Padding(
              padding: const EdgeInsets.fromLTRB(18, 0, 18, 12),
              child: Text(
                'Clock offset chart will appear after 2 precision measurements.',
                style: WatchTheme.label(
                  fontSize: 12.5,
                  color: WatchTheme.textMuted,
                ),
              ),
            ),
          const Divider(indent: 18, endIndent: 18),
          Padding(
            padding: const EdgeInsets.fromLTRB(18, 12, 18, 16),
            child: Row(
              children: [
                Expanded(
                  child: DropdownButtonFormField<int>(
                    value: validMeasureVal,
                    decoration: InputDecoration(
                      labelText: 'Auto-Measure',
                      border: OutlineInputBorder(
                        borderRadius: BorderRadius.circular(12),
                      ),
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 12,
                        vertical: 10,
                      ),
                    ),
                    items: _clockScheduleOptions
                        .map(
                          (o) => DropdownMenuItem<int>(
                            value: o.minutes,
                            child: Text(o.label),
                          ),
                        )
                        .toList(),
                    onChanged: (v) {
                      if (v != null) ble.setAutoMeasureMinutes(v);
                    },
                  ),
                ),
                const SizedBox(width: 12),
                Expanded(
                  child: DropdownButtonFormField<int>(
                    value: validSyncVal,
                    decoration: InputDecoration(
                      labelText: 'Auto-Sync',
                      border: OutlineInputBorder(
                        borderRadius: BorderRadius.circular(12),
                      ),
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 12,
                        vertical: 10,
                      ),
                    ),
                    items: _clockScheduleOptions
                        .map(
                          (o) => DropdownMenuItem<int>(
                            value: o.minutes,
                            child: Text(o.label),
                          ),
                        )
                        .toList(),
                    onChanged: (v) {
                      if (v != null) ble.setAutoSyncMinutes(v);
                    },
                  ),
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildNotificationsCard(BuildContext context) {
    final listenerOk = ble.notifListenerGranted;

    return SettingsGroupCard(
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          ListTile(
            contentPadding: const EdgeInsets.symmetric(
              horizontal: 18,
              vertical: 4,
            ),
            leading: CircleAvatar(
              backgroundColor: listenerOk
                  ? const Color(0xFFE6F4EA)
                  : const Color(0xFFFCE8E6),
              foregroundColor: listenerOk
                  ? WatchTheme.statusGreen
                  : WatchTheme.alertRed,
              child: Icon(
                listenerOk
                    ? Icons.notifications_active_outlined
                    : Icons.notifications_off_outlined,
              ),
            ),
            title: Text(
              listenerOk ? 'Phone OS Bridge Active' : 'Phone OS Access Off',
            ),
            subtitle: Text(
              listenerOk
                  ? 'Forwarding phone notifications & media to watch'
                  : 'Grant notification access in Android Settings',
            ),
            trailing: listenerOk
                ? FilledButton.tonalIcon(
                    onPressed: () {
                      Navigator.of(context).push(
                        MaterialPageRoute<void>(
                          builder: (_) => NotificationHistoryScreen(ble: ble),
                        ),
                      );
                    },
                    icon: const Icon(Icons.history, size: 18),
                    label: Text(
                      ble.recentSentNotifications.isNotEmpty
                          ? 'History (${ble.recentSentNotifications.length})'
                          : 'History',
                    ),
                  )
                : FilledButton(
                    onPressed: ble.openNotifListenerSettings,
                    child: const Text('Enable'),
                  ),
          ),
          const Divider(indent: 18, endIndent: 18),
          ListTile(
            contentPadding: const EdgeInsets.symmetric(
              horizontal: 18,
              vertical: 2,
            ),
            leading: CircleAvatar(
              backgroundColor: ble.isQuietHoursActiveNow
                  ? const Color(0xFFD3E3FD)
                  : WatchTheme.surfaceSubtle,
              foregroundColor: ble.isQuietHoursActiveNow
                  ? WatchTheme.plotBlue
                  : WatchTheme.textMuted,
              child: Icon(
                ble.isQuietHoursActiveNow
                    ? Icons.bedtime_outlined
                    : Icons.tune_outlined,
              ),
            ),
            title: const Text('Notification Settings'),
            subtitle: Text(
              '${ble.enabledNotifApps.length} ${ble.enabledNotifApps.length == 1 ? 'app' : 'apps'} allowed · ${ble.formatQuietWindowSummary()}',
            ),
            trailing: const Icon(Icons.chevron_right),
            onTap: () {
              Navigator.of(context).push(
                MaterialPageRoute<void>(
                  builder: (_) => NotificationSettingsScreen(ble: ble),
                ),
              );
            },
          ),
          const Divider(indent: 18, endIndent: 18),
          Padding(
            padding: const EdgeInsets.all(16),
            child: Row(
              children: [
                Expanded(
                  child: FilledButton.tonal(
                    onPressed: () => ble.sendNotification(
                      urgent: true,
                      source: 'Phone Call',
                      title: 'Alice Smith',
                      body:
                          'Incoming mobile call (+44 7700 900077). Press SW4 bottom-right on watch to dismiss.',
                    ),
                    child: const Text('Test Call'),
                  ),
                ),
                const SizedBox(width: 8),
                Expanded(
                  child: OutlinedButton(
                    onPressed: () => ble.sendNotification(
                      urgent: false,
                      source: 'Telegram',
                      title: 'Wordle group 2: Dad UK',
                      body: 'Wordle 1,983 2/6\n\n🟨⬜⬜🟩⬜\n🟩🟩🟩🟩🟩\nNice one! 👍🔥',
                    ),
                    child: const Text('Test Short'),
                  ),
                ),
                const SizedBox(width: 8),
                Expanded(
                  child: OutlinedButton(
                    onPressed: () => ble.sendNotification(
                      urgent: false,
                      source: 'Signal',
                      title: 'Hardware Team',
                      body:
                          'Rev13 field test checklist: 1. Verify BMM150 8-byte AUX burst compass heading. 2. Check LED2 time popup circle at (159, 114). 3. Scroll this long message using left/right buttons and dismiss with bottom-right.',
                    ),
                    child: const Text('Test Long'),
                  ),
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }

  IconData _weatherIconFor(String icon) {
    switch (icon) {
      case 'clear-day':
        return Icons.wb_sunny_outlined;
      case 'clear-night':
        return Icons.nightlight_outlined;
      case 'rain':
        return Icons.water_drop_outlined;
      case 'snow':
      case 'sleet':
        return Icons.ac_unit_outlined;
      case 'wind':
        return Icons.air;
      case 'fog':
        return Icons.foggy;
      case 'partly-cloudy-day':
      case 'partly-cloudy-night':
      case 'cloudy':
      default:
        return Icons.cloud_outlined;
    }
  }

  Widget _buildWeatherCard(BuildContext context) {
    final f = weather.forecast;
    final now = DateTime.now();
    final radarPng = weather.radarPreviewPng;

    final headerTitle = f != null
        ? '${f.tempC.toStringAsFixed(1)}°C • ${f.currentCondition.isNotEmpty ? f.currentCondition : "Forecast"}'
        : 'No forecast yet';
    final locStr = f != null
        ? (f.placeName.isNotEmpty
            ? f.placeName
            : '${f.lat.toStringAsFixed(2)}, ${f.lon.toStringAsFixed(2)}')
        : 'Configure API keys in Weather Settings';
    final headerSub = f != null
        ? '$locStr • ${_formatAgo(now, f.fetchedAt)}'
        : locStr;

    return SettingsGroupCard(
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          ListTile(
            contentPadding: const EdgeInsets.symmetric(
              horizontal: 18,
              vertical: 6,
            ),
            leading: CircleAvatar(
              backgroundColor: const Color(0xFFD3E3FD),
              foregroundColor: WatchTheme.plotBlue,
              child: Icon(
                f != null ? _weatherIconFor(f.icon) : Icons.cloud_outlined,
              ),
            ),
            title: Text(headerTitle),
            subtitle: Text(headerSub),
            trailing: FilledButton.tonalIcon(
              onPressed: weather.refreshing
                  ? null
                  : () => weather.refreshAll(forceFreshLocation: true),
              icon: weather.refreshing
                  ? const SizedBox(
                      width: 16,
                      height: 16,
                      child: CircularProgressIndicator(strokeWidth: 2),
                    )
                  : const Icon(Icons.refresh, size: 18),
              label: Text(weather.refreshing ? 'Loading' : 'Refresh'),
            ),
          ),
          if (f != null) ...[
            if (f.minutelySummary.isNotEmpty || f.daySummary.isNotEmpty)
              Padding(
                padding: const EdgeInsets.fromLTRB(18, 0, 18, 12),
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    if (f.minutelySummary.isNotEmpty)
                      Text(
                        'Next 60m: ${f.minutelySummary}',
                        style: const TextStyle(
                          fontSize: 13.5,
                          fontWeight: FontWeight.w500,
                          color: WatchTheme.plotBlue,
                          height: 1.35,
                        ),
                      ),
                    if (f.minutelySummary.isNotEmpty && f.daySummary.isNotEmpty)
                      const SizedBox(height: 4),
                    if (f.daySummary.isNotEmpty)
                      Text(
                        'Next 24h: ${f.daySummary}',
                        style: const TextStyle(
                          fontSize: 14,
                          color: WatchTheme.textPrimary,
                          height: 1.35,
                        ),
                      ),
                  ],
                ),
              ),
            const Divider(indent: 18, endIndent: 18),
            Padding(
              padding: const EdgeInsets.symmetric(horizontal: 18, vertical: 14),
              child: Row(
                children: [
                  Expanded(
                    child: _buildSubMetric(
                      'Rain Chance',
                      '${f.precipProbPct}%',
                      valueColor: f.precipProbPct >= 50
                          ? WatchTheme.plotBlue
                          : WatchTheme.textPrimary,
                    ),
                  ),
                  Expanded(
                    child: _buildSubMetric(
                      'Wind',
                      '${f.windKmh.round()} km/h',
                    ),
                  ),
                  Expanded(
                    child: _buildSubMetric(
                      'High / Low',
                      '${f.highC.round()}° / ${f.lowC.round()}°',
                    ),
                  ),
                ],
              ),
            ),
          ],
          if (weather.radarHistory.isNotEmpty || radarPng != null) ...[
            const Divider(indent: 18, endIndent: 18),
            Builder(
              builder: (_) {
                final history = weather.radarHistory;
                final hasHistory = history.isNotEmpty;
                final int effectiveIdx = hasHistory
                    ? (_selectedRadarIdx == null
                        ? history.length - 1
                        : _selectedRadarIdx!.clamp(0, history.length - 1))
                    : 0;
                final HasioRadarHistoryEntry? activeFrame =
                    hasHistory ? history[effectiveIdx] : null;
                final Uint8List activePng =
                    activeFrame?.previewPng ?? radarPng!;
                final DateTime? activeTime =
                    activeFrame?.fetchedAt ?? weather.radarFetchedAt;
                final bool activeRain = activeFrame?.hasRain ??
                    ((weather.rainNowPixels + weather.rainFcstPixels) > 0);
                final bool isLatest =
                    !hasHistory || effectiveIdx >= history.length - 1;
                final bool canPrev = hasHistory && effectiveIdx > 0;
                final bool canNext = hasHistory && !isLatest;

                String timeStampLabel = '';
                if (activeTime != null) {
                  final sameDay = activeTime.year == now.year &&
                      activeTime.month == now.month &&
                      activeTime.day == now.day;
                  final hhmm = DateFormat.Hm().format(activeTime);
                  timeStampLabel = sameDay ? hhmm : 'Yest $hhmm';
                }

                return Padding(
                  padding: const EdgeInsets.fromLTRB(18, 12, 18, 14),
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Row(
                        mainAxisAlignment: MainAxisAlignment.spaceBetween,
                        children: [
                          Text(
                            'Watch Rain Radar (Now + 30m)',
                            style: WatchTheme.label(fontSize: 13),
                          ),
                          if (activeTime != null)
                            Text(
                              '${activeRain ? "Rain" : "Dry"} • $timeStampLabel',
                              style: WatchTheme.monoMicro(
                                fontSize: 13,
                                color: isLatest
                                    ? WatchTheme.textMuted
                                    : WatchTheme.plotBlue,
                              ),
                            ),
                        ],
                      ),
                      const SizedBox(height: 10),
                      LayoutBuilder(
                        builder: (_, constraints) {
                          final imgSize =
                              (constraints.maxWidth - 104).clamp(140.0, 220.0);
                          return Row(
                            mainAxisAlignment: MainAxisAlignment.center,
                            crossAxisAlignment: CrossAxisAlignment.center,
                            children: [
                              IconButton.filledTonal(
                                tooltip: 'Previous radar image',
                                onPressed: canPrev
                                    ? () => setState(
                                          () => _selectedRadarIdx =
                                              effectiveIdx - 1,
                                        )
                                    : null,
                                icon: const Icon(Icons.chevron_left),
                              ),
                              const SizedBox(width: 8),
                              GestureDetector(
                                onTap: () => _openExpandedRadarViewer(
                                  context,
                                  initialIndex: effectiveIdx,
                                ),
                                child: Stack(
                                  children: [
                                    Image.memory(
                                      activePng,
                                      width: imgSize,
                                      height: imgSize,
                                      fit: BoxFit.fill,
                                      filterQuality: FilterQuality.none,
                                      gaplessPlayback: true,
                                    ),
                                    Positioned(
                                      top: 6,
                                      right: 6,
                                      child: Container(
                                        padding: const EdgeInsets.all(4),
                                        decoration: BoxDecoration(
                                          color: Colors.black.withValues(alpha: 0.65),
                                          borderRadius: BorderRadius.circular(6),
                                        ),
                                        child: const Icon(
                                          Icons.open_in_full,
                                          size: 14,
                                          color: Colors.white,
                                        ),
                                      ),
                                    ),
                                  ],
                                ),
                              ),
                              const SizedBox(width: 8),
                              IconButton.filledTonal(
                                tooltip: 'Next radar image',
                                onPressed: canNext
                                    ? () => setState(() {
                                          final nextIdx = effectiveIdx + 1;
                                          _selectedRadarIdx =
                                              nextIdx >= history.length - 1
                                                  ? null
                                                  : nextIdx;
                                        })
                                    : null,
                                icon: const Icon(Icons.chevron_right),
                              ),
                            ],
                          );
                        },
                      ),
                      const SizedBox(height: 10),
                      Row(
                        children: [
                          Expanded(
                            child: Text(
                              hasHistory
                                  ? '${effectiveIdx + 1} / ${history.length} (24h)${activeTime != null ? " • ${_formatAgo(now, activeTime)}" : ""}'
                                  : (activeTime != null
                                      ? _formatAgo(now, activeTime)
                                      : ''),
                              style: WatchTheme.monoMicro(
                                fontSize: 13,
                                color: WatchTheme.textMuted,
                              ),
                              overflow: TextOverflow.ellipsis,
                            ),
                          ),
                          const SizedBox(width: 8),
                          OutlinedButton.icon(
                            style: OutlinedButton.styleFrom(
                              visualDensity: VisualDensity.compact,
                              padding: const EdgeInsets.symmetric(
                                horizontal: 10,
                                vertical: 6,
                              ),
                            ),
                            onPressed: isLatest
                                ? null
                                : () =>
                                    setState(() => _selectedRadarIdx = null),
                            icon: const Icon(Icons.last_page, size: 17),
                            label: const Text('Most Recent'),
                          ),
                        ],
                      ),
                    ],
                  ),
                );
              },
            ),
          ] else if (weather.hasRainbowAiKey) ...[
            const Divider(indent: 18, endIndent: 18),
            Padding(
              padding: const EdgeInsets.fromLTRB(18, 12, 18, 12),
              child: Text(
                weather.refreshing
                    ? 'Loading watch rain radar...'
                    : 'Tap Refresh to load the watch rain radar image.',
                style: WatchTheme.label(fontSize: 13),
              ),
            ),
          ],
          if (weather.lastError != null) ...[
            const Divider(indent: 18, endIndent: 18),
            Padding(
              padding: const EdgeInsets.fromLTRB(18, 10, 18, 10),
              child: Text(
                weather.lastError!,
                style: const TextStyle(
                  fontSize: 13,
                  color: WatchTheme.alertRed,
                ),
              ),
            ),
          ],
          const Divider(indent: 18, endIndent: 18),
          Builder(
            builder: (_) {
              final keysCount = (weather.hasPirateWeatherKey ? 1 : 0) +
                  (weather.hasRainbowAiKey ? 1 : 0);
              final keysSummary = keysCount == 2
                  ? 'API keys set'
                  : keysCount == 1
                      ? '1 of 2 API keys set'
                      : 'API keys needed';
              final summary =
                  'Every 2h · ${weather.locationPermissionLabel} · $keysSummary';
              return ListTile(
                contentPadding: const EdgeInsets.symmetric(
                  horizontal: 18,
                  vertical: 2,
                ),
                leading: const CircleAvatar(
                  backgroundColor: WatchTheme.surfaceSubtle,
                  foregroundColor: WatchTheme.textMuted,
                  child: Icon(Icons.tune_outlined),
                ),
                title: const Text('Weather Settings'),
                subtitle: Text(summary),
                trailing: const Icon(Icons.chevron_right),
                onTap: () {
                  Navigator.of(context).push(
                    MaterialPageRoute<void>(
                      builder: (_) => WeatherSettingsScreen(weather: weather),
                    ),
                  );
                },
              );
            },
          ),
        ],
      ),
    );
  }

  Widget _buildBatteryPowerCard(
    BuildContext context,
    HasioLiveTelemetry? live,
    ({double avgCurrentUa, double avgPowerMw, double hoursCovered}) discharge24h,
  ) {
    final latestSensor = ble.latestSensorRecord;
    final hasSoc = latestSensor?.socPct != null;
    final soc = latestSensor?.socPct?.toDouble() ?? 0.0;
    final lowBatt = hasSoc && soc < 15.0;
    final barColor = lowBatt ? WatchTheme.alertRed : WatchTheme.plotBlue;

    final vbat = latestSensor?.vbatMv != null
        ? '${(latestSensor!.vbatMv! / 1000.0).toStringAsFixed(3)} V'
        : '-- V';
    final avgDrain = discharge24h.avgCurrentUa > 0
        ? '${discharge24h.avgCurrentUa.toStringAsFixed(0)} µA'
        : '-- µA';

    final runtimeStr = live == null
        ? (latestSensor != null ? 'From latest synced log' : 'No telemetry yet')
        : 'SoH ${live.sohPct.toStringAsFixed(1)}%  •  '
            '${live.tteMin > 0 ? "TTE ${(live.tteMin / 60.0).toStringAsFixed(1)} h" : (live.usbPresent ? "USB Docked" : "Standby")}';

    return SettingsGroupCard(
      padding: const EdgeInsets.all(18),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            crossAxisAlignment: CrossAxisAlignment.center,
            children: [
              Text(
                hasSoc ? '${soc.toStringAsFixed(0)}%' : '--%',
                style: WatchTheme.monoHero(
                  fontSize: 38,
                  color: lowBatt
                      ? WatchTheme.alertRed
                      : WatchTheme.textPrimary,
                ),
              ),
              const SizedBox(width: 18),
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    LinearProgressIndicator(
                      value: hasSoc ? (soc / 100.0).clamp(0.0, 1.0) : 0.0,
                      minHeight: 10,
                      borderRadius: BorderRadius.circular(5),
                      backgroundColor: WatchTheme.surfaceSubtle,
                      color: barColor,
                    ),
                    const SizedBox(height: 8),
                    Text(
                      runtimeStr,
                      style: WatchTheme.monoMicro(
                        fontSize: 13.5,
                        color: WatchTheme.textMuted,
                      ),
                    ),
                  ],
                ),
              ),
            ],
          ),
          const Padding(
            padding: EdgeInsets.symmetric(vertical: 14),
            child: Divider(height: 1),
          ),
          Row(
            children: [
              Expanded(child: _buildSubMetric('Voltage', vbat)),
              Expanded(child: _buildSubMetric('24h Avg Drain', avgDrain)),
            ],
          ),
        ],
      ),
    );
  }

  Widget _buildLiveSensorsCard(
    BuildContext context,
    HasioLiveTelemetry? live,
  ) {
    final latestSensor = ble.latestSensorRecord;
    final latestLog = ble.latestLogRecord;
    final temp = latestSensor?.tempC != null
        ? '${latestSensor!.tempC!.toStringAsFixed(2)} °C'
        : '-- °C';
    final rh = latestSensor?.rhPct != null
        ? '${latestSensor!.rhPct!.toStringAsFixed(1)} %RH'
        : '-- %RH';
    final steps =
        live != null ? NumberFormat.decimalPattern().format(live.steps) : '--';
    final bootSeq =
        latestLog != null ? '#${latestLog.bootId} / ${latestLog.seq}' : '--';

    return SettingsGroupCard(
      padding: const EdgeInsets.all(18),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Expanded(child: _buildSubMetric('Temperature', temp)),
              Expanded(child: _buildSubMetric('Humidity', rh)),
            ],
          ),
          const SizedBox(height: 14),
          Row(
            children: [
              Expanded(child: _buildSubMetric('Steps Today', steps)),
              Expanded(child: _buildSubMetric('Boot / Seq', bootSeq)),
            ],
          ),
        ],
      ),
    );
  }

  Widget _buildTransducerCard(BuildContext context, HasioLiveTelemetry? live) {
    final isRinging = live?.findingWatch ?? false;

    return SettingsGroupCard(
      color: isRinging ? const Color(0xFFFCE8E6) : WatchTheme.surface,
      padding: const EdgeInsets.all(18),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          DropdownButtonFormField<HasioTune>(
            value: ble.selectedFindTune,
            decoration: InputDecoration(
              labelText: 'Alarm Tune',
              prefixIcon: const Icon(Icons.music_note_outlined),
              border: OutlineInputBorder(
                borderRadius: BorderRadius.circular(12),
              ),
              contentPadding: const EdgeInsets.symmetric(
                horizontal: 14,
                vertical: 12,
              ),
            ),
            items: HasioTune.values
                .map(
                  (t) => DropdownMenuItem(
                    value: t,
                    child: Text(t.label),
                  ),
                )
                .toList(),
            onChanged: (t) {
              if (t != null) ble.setSelectedFindTune(t);
            },
          ),
          const SizedBox(height: 14),
          Row(
            children: [
              Expanded(
                child: FilledButton.icon(
                  style: isRinging
                      ? FilledButton.styleFrom(
                          backgroundColor: WatchTheme.alertRed,
                          foregroundColor: Colors.white,
                        )
                      : null,
                  onPressed: isRinging
                      ? ble.stopFindMyWatch
                      : ble.triggerFindMyWatch,
                  icon: Icon(
                    isRinging ? Icons.stop_circle_outlined : Icons.volume_up,
                    size: 18,
                  ),
                  label: Text(
                    isRinging ? 'Stop Alarm' : 'Ring Watch',
                  ),
                ),
              ),
              const SizedBox(width: 10),
              FilledButton.tonalIcon(
                onPressed: ble.triggerBacklight5s,
                icon: const Icon(Icons.light_mode_outlined, size: 18),
                label: const Text('5s LED'),
              ),
            ],
          ),
        ],
      ),
    );
  }

  double _pickClockErrTimeIntervalMs(double spanMs) {
    final spanSec = spanMs / 1000.0;
    const stepsSec = <int>[
      10,
      15,
      30,
      60,
      120,
      300,
      600,
      900,
      1800,
      3600,
      7200,
      14400,
      21600,
      43200,
    ];
    for (final s in stepsSec) {
      if ((spanSec / s) <= 4.5) {
        return s * 1000.0;
      }
    }
    return 43200 * 1000.0;
  }

  /// Signed logarithmic transform (piecewise linear inside ±1 ms, exact log10 decades outside):
  ///   0 -> 0 ms, ±1 -> ±1 ms, ±2 -> ±10 ms, ±3 -> ±100 ms, ±4 -> ±1 s, ±5 -> ±10 s
  double _clockErrSecToLogY(double errSec) {
    final ms = errSec * 1000.0;
    if (ms.abs() <= 1.0) {
      return ms;
    }
    final log10Val = math.log(ms.abs()) / math.ln10;
    return ms.sign * (1.0 + log10Val);
  }

  String _formatLogYTick(double logY) {
    final k = logY.round();
    if ((logY - k).abs() > 0.08) return '';
    if (k == 0) return '0';
    final sign = k > 0 ? '+' : '-';
    return switch (k.abs()) {
      1 => '${sign}1ms',
      2 => '${sign}10ms',
      3 => '${sign}100ms',
      4 => '${sign}1s',
      5 => '${sign}10s',
      6 => '${sign}100s',
      _ => '$sign${math.pow(10, k.abs() - 1)}ms',
    };
  }

  Widget _buildInlineClockErrorChart(BuildContext context) {
    final pts = ble.clockErrorHistory;
    final firstMs = pts.first.timestamp.millisecondsSinceEpoch.toDouble();
    final lastMs = pts.last.timestamp.millisecondsSinceEpoch.toDouble();
    final minX = firstMs;
    final maxX = (lastMs > firstMs) ? lastMs : (firstMs + 60000.0);
    final spanMs = maxX - minX;
    final xInterval = _pickClockErrTimeIntervalMs(spanMs);

    double rawMinSec = pts.first.errorSec;
    double rawMaxSec = pts.first.errorSec;
    double maxAbsLogY = 2.0; // Always show at least ±10 ms decade on log scale
    for (final p in pts) {
      if (p.errorSec < rawMinSec) rawMinSec = p.errorSec;
      if (p.errorSec > rawMaxSec) rawMaxSec = p.errorSec;
      final ly = _clockErrSecToLogY(p.errorSec).abs();
      if (ly > maxAbsLogY) maxAbsLogY = ly;
    }

    final topDecade = (maxAbsLogY.ceil()).clamp(2, 6).toDouble();
    final minY = -topDecade - 0.25;
    final maxY = topDecade + 0.25;
    const double yInterval = 1.0;
    final showSecondsOnX = spanMs < 5 * 60 * 1000.0;
    final syncPts = pts.where((p) => p.committed == true).toList();

    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Row(
          mainAxisAlignment: MainAxisAlignment.spaceBetween,
          children: [
            Text(
              'Clock Offset Over Time (log scale)',
              style: WatchTheme.label(fontSize: 13.5),
            ),
            Text(
              '${_formatClockOffsetVal(rawMinSec)} .. ${_formatClockOffsetVal(rawMaxSec)}',
              style: WatchTheme.monoMicro(
                fontSize: 12.5,
                color: WatchTheme.textMuted,
              ),
            ),
          ],
        ),
        if (syncPts.isNotEmpty) ...[
          const SizedBox(height: 3),
          Row(
            children: [
              Container(
                width: 10,
                height: 2,
                color: WatchTheme.accentAmber,
              ),
              const SizedBox(width: 6),
              Text(
                'Vertical dashed lines = Clock Sync (${syncPts.length})',
                style: WatchTheme.monoMicro(
                  fontSize: 11.5,
                  color: WatchTheme.textMuted,
                ),
              ),
            ],
          ),
        ],
        const SizedBox(height: 8),
        SizedBox(
          height: 164,
          child: Padding(
            padding: const EdgeInsets.only(right: 12, top: 4, bottom: 4),
            child: LineChart(
              duration: Duration.zero,
              LineChartData(
                clipData: const FlClipData.horizontal(),
                minX: minX,
                maxX: maxX,
                minY: minY,
                maxY: maxY,
                extraLinesData: ExtraLinesData(
                  horizontalLines: [
                    HorizontalLine(
                      y: 0,
                      color: WatchTheme.textDim.withValues(alpha: 0.45),
                      strokeWidth: 1,
                      dashArray: [4, 4],
                    ),
                  ],
                  verticalLines: [
                    for (final sp in syncPts)
                      VerticalLine(
                        x: sp.timestamp.millisecondsSinceEpoch.toDouble(),
                        color: WatchTheme.accentAmber.withValues(alpha: 0.8),
                        strokeWidth: 1.4,
                        dashArray: [3, 3],
                      ),
                  ],
                ),
                lineTouchData: LineTouchData(
                  getTouchLineEnd: (barData, spotIndex) =>
                      barData.spots[spotIndex].y,
                  getTouchLineStart: (barData, spotIndex) =>
                      barData.spots[spotIndex].y + (26.0 / 126.0) * (maxY - minY),
                  getTouchedSpotIndicator: (barData, spotIndexes) => spotIndexes
                      .map(
                        (index) => TouchedSpotIndicatorData(
                          const FlLine(
                            color: WatchTheme.plotBlue,
                            strokeWidth: 2,
                          ),
                          FlDotData(
                            show: true,
                            getDotPainter: (spot, percent, bar, idx) =>
                                FlDotCirclePainter(
                              radius: 5,
                              color: WatchTheme.plotBlue,
                              strokeWidth: 1.5,
                              strokeColor: Colors.white,
                            ),
                          ),
                        ),
                      )
                      .toList(),
                  touchTooltipData: LineTouchTooltipData(
                    getTooltipColor: (_) => Colors.white,
                    tooltipBorder: const BorderSide(
                      color: WatchTheme.border,
                      width: 1,
                    ),
                    tooltipRoundedRadius: 8,
                    tooltipPadding: const EdgeInsets.symmetric(
                      horizontal: 10,
                      vertical: 6,
                    ),
                    tooltipMargin: 24,
                    fitInsideHorizontally: true,
                    fitInsideVertically: false,
                    getTooltipItems: (touchedSpots) => touchedSpots.map((s) {
                      final idx = s.spotIndex.clamp(0, pts.length - 1);
                      final pt = pts[idx];
                      final dt = DateTime.fromMillisecondsSinceEpoch(
                        s.x.round(),
                      );
                      final timeStr = DateFormat('HH:mm:ss').format(dt);
                      final rttSuffix = pt.rttMs != null
                          ? ' · RTT ${pt.rttMs!.toStringAsFixed(1)}ms'
                          : '';
                      final syncSuffix = pt.committed == true ? ' · SYNC' : '';
                      return LineTooltipItem(
                        '${_formatClockOffsetVal(pt.errorSec, uncertaintyMs: pt.uncertaintyMs)}\n',
                        const TextStyle(
                          color: WatchTheme.plotBlue,
                          fontWeight: FontWeight.w700,
                          fontSize: 13.5,
                        ),
                        children: [
                          TextSpan(
                            text: '$timeStr$rttSuffix$syncSuffix',
                            style: const TextStyle(
                              color: WatchTheme.textMuted,
                              fontWeight: FontWeight.w500,
                              fontSize: 11.5,
                            ),
                          ),
                        ],
                      );
                    }).toList(),
                  ),
                ),
                gridData: FlGridData(
                  show: true,
                  drawHorizontalLine: true,
                  drawVerticalLine: true,
                  horizontalInterval: yInterval,
                  verticalInterval: xInterval,
                  getDrawingHorizontalLine: (_) => const FlLine(
                    color: WatchTheme.gridLine,
                    strokeWidth: 1,
                  ),
                  getDrawingVerticalLine: (_) => const FlLine(
                    color: WatchTheme.gridLine,
                    strokeWidth: 1,
                  ),
                ),
                titlesData: FlTitlesData(
                  topTitles: const AxisTitles(
                    sideTitles: SideTitles(showTitles: false),
                  ),
                  rightTitles: const AxisTitles(
                    sideTitles: SideTitles(showTitles: false),
                  ),
                  leftTitles: AxisTitles(
                    sideTitles: SideTitles(
                      showTitles: true,
                      reservedSize: 52,
                      interval: yInterval,
                      minIncluded: false,
                      maxIncluded: false,
                      getTitlesWidget: (val, meta) {
                        final label = _formatLogYTick(val);
                        if (label.isEmpty) return const SizedBox.shrink();
                        return Text(
                          label,
                          style: WatchTheme.monoMicro(fontSize: 11.5),
                        );
                      },
                    ),
                  ),
                  bottomTitles: AxisTitles(
                    sideTitles: SideTitles(
                      showTitles: true,
                      reservedSize: 26,
                      interval: xInterval,
                      minIncluded: false,
                      maxIncluded: false,
                      getTitlesWidget: (val, meta) {
                        final dt = DateTime.fromMillisecondsSinceEpoch(
                          val.round(),
                        );
                        final fmt = showSecondsOnX
                            ? DateFormat('HH:mm:ss')
                            : DateFormat('HH:mm');
                        return SideTitleWidget(
                          axisSide: meta.axisSide,
                          space: 6,
                          child: Text(
                            fmt.format(dt),
                            style: WatchTheme.monoMicro(fontSize: 11.5),
                          ),
                        );
                      },
                    ),
                  ),
                ),
                borderData: FlBorderData(
                  show: true,
                  border: Border.all(color: WatchTheme.border, width: 1),
                ),
                lineBarsData: [
                  LineChartBarData(
                    spots: [
                      for (final p in pts)
                        FlSpot(
                          p.timestamp.millisecondsSinceEpoch.toDouble(),
                          _clockErrSecToLogY(p.errorSec),
                        ),
                    ],
                    isCurved: false,
                    color: WatchTheme.plotBlue,
                    barWidth: 2.2,
                    dotData: FlDotData(show: pts.length <= 24),
                    belowBarData: BarAreaData(show: false),
                  ),
                ],
              ),
            ),
          ),
        ),
      ],
    );
  }

  Widget _buildInlineRssiChart(BuildContext context) {
    final pts = ble.rssiHistory;
    // Fixed 60-sample window [-60..0]: newest point is always at x=0 ("Now")
    // and older points sit at x = -(pts.length - 1 - i). When new data arrives,
    // points translate purely horizontally to the left with zero animation.
    const double windowSpan = 60.0;
    const double xInterval = 15.0;

    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Text(
          'BLE Signal Strength (dBm)',
          style: WatchTheme.label(fontSize: 13.5),
        ),
        const SizedBox(height: 8),
        SizedBox(
          height: 152,
          child: Padding(
            padding: const EdgeInsets.only(right: 12, top: 4, bottom: 4),
            child: LineChart(
              duration: Duration.zero,
              LineChartData(
                clipData: const FlClipData.horizontal(),
                minX: -windowSpan,
                maxX: 0,
                minY: -100,
                maxY: -25,
                lineTouchData: LineTouchData(
                  getTouchLineEnd: (barData, spotIndex) =>
                      barData.spots[spotIndex].y,
                  getTouchLineStart: (barData, spotIndex) =>
                      barData.spots[spotIndex].y + (26.0 / 126.0) * 75.0,
                  getTouchedSpotIndicator: (barData, spotIndexes) => spotIndexes
                      .map(
                        (index) => TouchedSpotIndicatorData(
                          const FlLine(
                            color: WatchTheme.plotBlue,
                            strokeWidth: 2,
                          ),
                          FlDotData(
                            show: true,
                            getDotPainter: (spot, percent, bar, idx) =>
                                FlDotCirclePainter(
                              radius: 5,
                              color: WatchTheme.plotBlue,
                              strokeWidth: 1.5,
                              strokeColor: Colors.white,
                            ),
                          ),
                        ),
                      )
                      .toList(),
                  touchTooltipData: LineTouchTooltipData(
                    getTooltipColor: (_) => Colors.white,
                    tooltipBorder: const BorderSide(
                      color: WatchTheme.border,
                      width: 1,
                    ),
                    tooltipRoundedRadius: 8,
                    tooltipPadding: const EdgeInsets.symmetric(
                      horizontal: 10,
                      vertical: 6,
                    ),
                    tooltipMargin: 24,
                    fitInsideHorizontally: true,
                    fitInsideVertically: false,
                    getTooltipItems: (touchedSpots) => touchedSpots
                        .map(
                          (s) => LineTooltipItem(
                            '${s.y.toInt()} dBm',
                            const TextStyle(
                              color: WatchTheme.textPrimary,
                              fontWeight: FontWeight.w600,
                              fontSize: 13,
                            ),
                          ),
                        )
                        .toList(),
                  ),
                ),
                gridData: FlGridData(
                  show: true,
                  drawHorizontalLine: true,
                  drawVerticalLine: true,
                  horizontalInterval: 15,
                  verticalInterval: xInterval,
                  getDrawingHorizontalLine: (_) => const FlLine(
                    color: WatchTheme.gridLine,
                    strokeWidth: 1,
                  ),
                  getDrawingVerticalLine: (_) => const FlLine(
                    color: WatchTheme.gridLine,
                    strokeWidth: 1,
                  ),
                ),
                titlesData: FlTitlesData(
                  topTitles: const AxisTitles(
                    sideTitles: SideTitles(showTitles: false),
                  ),
                  rightTitles: const AxisTitles(
                    sideTitles: SideTitles(showTitles: false),
                  ),
                  leftTitles: AxisTitles(
                    sideTitles: SideTitles(
                      showTitles: true,
                      reservedSize: 40,
                      interval: 15,
                      getTitlesWidget: (val, meta) {
                        if (val < -95 || val > -40) {
                          return const SizedBox.shrink();
                        }
                        return Text(
                          '${val.toInt()}',
                          style: WatchTheme.monoMicro(fontSize: 11.5),
                        );
                      },
                    ),
                  ),
                  bottomTitles: AxisTitles(
                    sideTitles: SideTitles(
                      showTitles: true,
                      reservedSize: 26,
                      interval: xInterval,
                      getTitlesWidget: (val, meta) {
                        final offset = val.round();
                        return Padding(
                          padding: const EdgeInsets.only(top: 6),
                          child: Text(
                            offset >= 0 ? 'Now' : '$offset',
                            style: WatchTheme.monoMicro(fontSize: 11.5),
                          ),
                        );
                      },
                    ),
                  ),
                ),
                borderData: FlBorderData(
                  show: true,
                  border: Border.all(color: WatchTheme.border, width: 1),
                ),
                lineBarsData: [
                  LineChartBarData(
                    spots: [
                      for (int i = 0; i < pts.length; i++)
                        FlSpot(
                          -(pts.length - 1 - i).toDouble(),
                          pts[i].toDouble(),
                        ),
                    ],
                    isCurved: false,
                    color: WatchTheme.plotBlue,
                    barWidth: 2.2,
                    dotData: const FlDotData(show: false),
                    belowBarData: BarAreaData(show: false),
                  ),
                ],
              ),
            ),
          ),
        ),
      ],
    );
  }

  Future<void> _openExpandedRadarViewer(
    BuildContext context, {
    required int initialIndex,
  }) async {
    await Navigator.of(context).push(
      MaterialPageRoute<void>(
        fullscreenDialog: true,
        builder: (_) => _RadarZoomViewerScreen(
          weather: weather,
          initialIndex: initialIndex,
          formatAgo: _formatAgo,
          onIndexChanged: (newIdx, total) {
            if (!mounted) return;
            setState(() {
              _selectedRadarIdx = (newIdx >= total - 1) ? null : newIdx;
            });
          },
        ),
      ),
    );
  }

  Widget _buildSubMetric(
    String label,
    String value, {
    Color valueColor = WatchTheme.textPrimary,
  }) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Text(
          label,
          style: WatchTheme.label(fontSize: 13),
        ),
        const SizedBox(height: 3),
        Text(
          value,
          overflow: TextOverflow.ellipsis,
          style: WatchTheme.monoValue(
            fontSize: 15.5,
            color: valueColor,
          ),
        ),
      ],
    );
  }
}

class _RadarZoomViewerScreen extends StatefulWidget {
  final HasioWeatherService weather;
  final int initialIndex;
  final String Function(DateTime now, DateTime then) formatAgo;
  final void Function(int index, int total) onIndexChanged;

  const _RadarZoomViewerScreen({
    required this.weather,
    required this.initialIndex,
    required this.formatAgo,
    required this.onIndexChanged,
  });

  @override
  State<_RadarZoomViewerScreen> createState() => _RadarZoomViewerScreenState();
}

class _RadarZoomViewerScreenState extends State<_RadarZoomViewerScreen> {
  late PageController _pageCtrl;
  final TransformationController _zoomCtrl = TransformationController();
  int _currentIndex = 0;
  bool _isZoomed = false;
  TapDownDetails? _doubleTapDetails;

  List<HasioRadarHistoryEntry> _buildFrames() {
    final hist = widget.weather.radarHistory;
    if (hist.isNotEmpty) return hist;
    final png = widget.weather.radarPreviewPng;
    if (png == null) return const [];
    return [
      HasioRadarHistoryEntry(
        fetchedAt: widget.weather.radarFetchedAt ?? DateTime.now(),
        snapshotTs: 0,
        rainNowPixels: widget.weather.rainNowPixels,
        rainFcstPixels: widget.weather.rainFcstPixels,
        previewPng: png,
      ),
    ];
  }

  @override
  void initState() {
    super.initState();
    final frames = _buildFrames();
    _currentIndex = frames.isEmpty
        ? 0
        : widget.initialIndex.clamp(0, frames.length - 1);
    _pageCtrl = PageController(initialPage: _currentIndex);
    _zoomCtrl.addListener(_onZoomChanged);
  }

  void _onZoomChanged() {
    final scale = _zoomCtrl.value.getMaxScaleOnAxis();
    final zoomed = scale > 1.03;
    if (zoomed != _isZoomed && mounted) {
      setState(() => _isZoomed = zoomed);
    }
  }

  void _resetZoom() {
    _zoomCtrl.value = Matrix4.identity();
    if (_isZoomed && mounted) {
      setState(() => _isZoomed = false);
    }
  }

  void _handleDoubleTap() {
    if (_isZoomed) {
      _resetZoom();
      return;
    }
    final pos = _doubleTapDetails?.localPosition;
    const double targetScale = 2.5;
    if (pos == null) {
      _zoomCtrl.value = Matrix4.identity()..scale(targetScale);
    } else {
      final dx = -pos.dx * (targetScale - 1.0);
      final dy = -pos.dy * (targetScale - 1.0);
      _zoomCtrl.value = Matrix4.identity()
        ..translate(dx, dy)
        ..scale(targetScale);
    }
  }

  void _goToPage(int targetIdx, int total) {
    if (total <= 0) return;
    final clamped = targetIdx.clamp(0, total - 1);
    _resetZoom();
    _pageCtrl.animateToPage(
      clamped,
      duration: const Duration(milliseconds: 220),
      curve: Curves.easeOutCubic,
    );
  }

  @override
  void dispose() {
    _zoomCtrl.removeListener(_onZoomChanged);
    _zoomCtrl.dispose();
    _pageCtrl.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return AnimatedBuilder(
      animation: widget.weather,
      builder: (context, _) {
        final frames = _buildFrames();
        if (frames.isEmpty) {
          return Scaffold(
            backgroundColor: const Color(0xFF12151A),
            appBar: AppBar(
              backgroundColor: const Color(0xFF12151A),
              foregroundColor: Colors.white,
              title: const Text('Rain Radar'),
            ),
            body: const Center(
              child: Text(
                'No radar frames available',
                style: TextStyle(color: Colors.white70),
              ),
            ),
          );
        }

        final idx = _currentIndex.clamp(0, frames.length - 1);
        final frame = frames[idx];
        final now = DateTime.now();
        final isLatest = idx >= frames.length - 1;
        final canPrev = idx > 0;
        final canNext = !isLatest;
        final sameDay = frame.fetchedAt.year == now.year &&
            frame.fetchedAt.month == now.month &&
            frame.fetchedAt.day == now.day;
        final hhmm = DateFormat('HH:mm').format(frame.fetchedAt);
        final timeStr = sameDay
            ? 'Today $hhmm'
            : '${DateFormat('dd MMM').format(frame.fetchedAt)} $hhmm';
        final agoStr = widget.formatAgo(now, frame.fetchedAt);

        return Scaffold(
          backgroundColor: const Color(0xFF12151A),
          appBar: AppBar(
            backgroundColor: const Color(0xFF12151A),
            foregroundColor: Colors.white,
            title: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(
                  '$timeStr • ${frame.hasRain ? "Rain" : "Dry"}',
                  style: const TextStyle(
                    fontSize: 16,
                    fontWeight: FontWeight.w600,
                    color: Colors.white,
                  ),
                ),
                Text(
                  'Frame ${idx + 1} of ${frames.length} • $agoStr',
                  style: const TextStyle(
                    fontSize: 12.5,
                    color: Colors.white70,
                  ),
                ),
              ],
            ),
            actions: [
              if (_isZoomed)
                TextButton.icon(
                  onPressed: _resetZoom,
                  icon: const Icon(
                    Icons.zoom_out_map,
                    size: 18,
                    color: Colors.lightBlueAccent,
                  ),
                  label: const Text(
                    '1x',
                    style: TextStyle(color: Colors.lightBlueAccent),
                  ),
                ),
              const SizedBox(width: 4),
            ],
          ),
          body: SafeArea(
            child: Column(
              children: [
                Expanded(
                  child: PageView.builder(
                    controller: _pageCtrl,
                    physics: _isZoomed
                        ? const NeverScrollableScrollPhysics()
                        : const BouncingScrollPhysics(),
                    itemCount: frames.length,
                    onPageChanged: (newIdx) {
                      _resetZoom();
                      setState(() => _currentIndex = newIdx);
                      widget.onIndexChanged(newIdx, frames.length);
                    },
                    itemBuilder: (context, pageIdx) {
                      final item = frames[pageIdx];
                      return Center(
                        child: GestureDetector(
                          onDoubleTapDown: (d) => _doubleTapDetails = d,
                          onDoubleTap: _handleDoubleTap,
                          child: InteractiveViewer(
                            transformationController:
                                pageIdx == idx ? _zoomCtrl : null,
                            minScale: 1.0,
                            maxScale: 6.0,
                            panEnabled: _isZoomed,
                            scaleEnabled: true,
                            child: Padding(
                              padding: const EdgeInsets.all(16),
                              child: AspectRatio(
                                aspectRatio: 1.0,
                                child: Image.memory(
                                  item.previewPng,
                                  fit: BoxFit.contain,
                                  filterQuality: FilterQuality.none,
                                  gaplessPlayback: true,
                                ),
                              ),
                            ),
                          ),
                        ),
                      );
                    },
                  ),
                ),
                Padding(
                  padding: const EdgeInsets.fromLTRB(16, 4, 16, 16),
                  child: Column(
                    children: [
                      Text(
                        _isZoomed
                            ? 'Drag to pan • Double-tap or pinch to reset zoom'
                            : 'Pinch or double-tap to zoom • Swipe left/right for older/newer',
                        style: const TextStyle(
                          fontSize: 12,
                          color: Colors.white54,
                        ),
                        textAlign: TextAlign.center,
                      ),
                      const SizedBox(height: 12),
                      Row(
                        children: [
                          IconButton.filledTonal(
                            tooltip: 'Older radar frame',
                            onPressed: canPrev
                                ? () => _goToPage(idx - 1, frames.length)
                                : null,
                            icon: const Icon(Icons.chevron_left),
                          ),
                          const SizedBox(width: 8),
                          Expanded(
                            child: Center(
                              child: OutlinedButton.icon(
                                style: OutlinedButton.styleFrom(
                                  foregroundColor: Colors.white,
                                  disabledForegroundColor: Colors.white38,
                                  side: BorderSide(
                                    color: isLatest
                                        ? Colors.white24
                                        : Colors.lightBlueAccent,
                                  ),
                                ),
                                onPressed: isLatest
                                    ? null
                                    : () => _goToPage(
                                          frames.length - 1,
                                          frames.length,
                                        ),
                                icon: const Icon(Icons.last_page, size: 18),
                                label: Text(
                                  isLatest ? 'Most Recent' : 'Jump to Latest',
                                ),
                              ),
                            ),
                          ),
                          const SizedBox(width: 8),
                          IconButton.filledTonal(
                            tooltip: 'Newer radar frame',
                            onPressed: canNext
                                ? () => _goToPage(idx + 1, frames.length)
                                : null,
                            icon: const Icon(Icons.chevron_right),
                          ),
                        ],
                      ),
                    ],
                  ),
                ),
              ],
            ),
          ),
        );
      },
    );
  }
}
