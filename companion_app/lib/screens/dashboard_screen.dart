import 'dart:async';
import 'package:fl_chart/fl_chart.dart';
import 'package:flutter/material.dart';
import 'package:intl/intl.dart';
import '../models/hasio_models.dart';
import '../services/hasio_ble_service.dart';
import '../theme/app_theme.dart';

class DashboardScreen extends StatefulWidget {
  final HasioBleService ble;

  const DashboardScreen({super.key, required this.ble});

  @override
  State<DashboardScreen> createState() => _DashboardScreenState();
}

class _DashboardScreenState extends State<DashboardScreen> {
  Timer? _clockTicker;

  HasioBleService get ble => widget.ble;

  @override
  void initState() {
    super.initState();
    _clockTicker = Timer.periodic(const Duration(seconds: 1), (_) {
      if (!ble.notifListenerGranted) {
        ble.refreshNotifListenerStatus();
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
              ? ('Connected · Encrypted (AES-128)', WatchTheme.statusGreen)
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
    final intervalVal = (live != null && live.connIntervalMs > 0)
        ? '${live.connIntervalMs} ms'
        : '-- ms';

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
                  flex: 5,
                  child: _buildSubMetric('MAC Address', ble.deviceLabel),
                ),
                Expanded(
                  flex: 3,
                  child: _buildSubMetric('RSSI', rssiVal),
                ),
                Expanded(
                  flex: 3,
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
          SwitchListTile(
            contentPadding: const EdgeInsets.symmetric(
              horizontal: 18,
              vertical: 2,
            ),
            title: const Text('Auto-reconnect in background'),
            subtitle: const Text('Connect automatically when watch is in range'),
            value: ble.autoReconnect,
            onChanged: ble.setAutoReconnect,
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

  Widget _buildClockCtsSyncCard(
    BuildContext context,
    HasioLiveTelemetry? live,
  ) {
    final now = DateTime.now();
    final hasEpoch = live != null && live.watchUtcEpochMs > 0;
    final lastHeardStr = hasEpoch ? _formatAgo(now, live.timestamp) : '--';

    String errStr = '--';
    Color errColor = WatchTheme.textPrimary;
    if (hasEpoch) {
      final errSec = live.clockErrorSec;
      final sign = errSec >= 0 ? '+' : '';
      if (errSec.abs() < 10.0) {
        errStr = '$sign${errSec.toStringAsFixed(2)} s';
      } else {
        errStr = '$sign${errSec.toStringAsFixed(0)} s';
      }
      if (errSec.abs() > 2.0) {
        errColor = WatchTheme.alertRed;
      }
    }

    final sinceSyncStr = ble.lastCtsSync != null
        ? _formatAgo(now, ble.lastCtsSync!)
        : 'Not synced';

    return SettingsGroupCard(
      child: Column(
        children: [
          ListTile(
            contentPadding: const EdgeInsets.symmetric(
              horizontal: 18,
              vertical: 4,
            ),
            leading: const CircleAvatar(
              backgroundColor: Color(0xFFD3E3FD),
              foregroundColor: WatchTheme.plotBlue,
              child: Icon(Icons.schedule),
            ),
            title: const Text('Current Time Service'),
            subtitle: Text('Last synced: $sinceSyncStr'),
            trailing: FilledButton.tonalIcon(
              onPressed: ble.syncTimeNow,
              icon: const Icon(Icons.sync, size: 18),
              label: const Text('Sync CTS'),
            ),
          ),
          const Divider(indent: 18, endIndent: 18),
          Padding(
            padding: const EdgeInsets.symmetric(horizontal: 18, vertical: 14),
            child: Row(
              children: [
                Expanded(
                  child: _buildSubMetric('Last Heard', lastHeardStr),
                ),
                Expanded(
                  child: _buildSubMetric(
                    'Last Clock Error',
                    errStr,
                    valueColor: errColor,
                  ),
                ),
                Expanded(
                  child: _buildSubMetric('Last CTS Sync', sinceSyncStr),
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
                ? FilledButton.tonal(
                    onPressed: () =>
                        ble.postAndroidSystemTestNotification(urgent: false),
                    child: const Text('OS Test'),
                  )
                : FilledButton(
                    onPressed: ble.openNotifListenerSettings,
                    child: const Text('Enable'),
                  ),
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
                      source: 'Messages',
                      title: 'Bob Jones',
                      body: 'On my way! See you outside in 5 minutes.',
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

  Widget _buildBatteryPowerCard(
    BuildContext context,
    HasioLiveTelemetry? live,
    ({double avgCurrentUa, double avgPowerMw, double hoursCovered}) discharge24h,
  ) {
    final soc = live?.socPct ?? 0.0;
    final lowBatt = live != null && soc < 15.0;
    final barColor = lowBatt ? WatchTheme.alertRed : WatchTheme.plotBlue;

    final vbat = live != null ? '${live.vbatV.toStringAsFixed(3)} V' : '-- V';
    final ibat = live != null
        ? '${live.ibatMa >= 0 ? "+" : ""}${live.ibatMa.toStringAsFixed(2)} mA'
        : '-- mA';
    final pwr =
        live != null ? '${live.powerMw.toStringAsFixed(2)} mW' : '-- mW';
    final avgDrain = discharge24h.avgCurrentUa > 0
        ? '${discharge24h.avgCurrentUa.toStringAsFixed(0)} µA'
        : '-- µA';

    final runtimeStr = live == null
        ? 'No live telemetry'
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
                live != null ? '${soc.toStringAsFixed(1)}%' : '--.-%',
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
                      value: live != null ? (soc / 100.0).clamp(0.0, 1.0) : 0.0,
                      minHeight: 10,
                      borderRadius: BorderRadius.circular(5),
                      backgroundColor: WatchTheme.surfaceSubtle,
                      color: barColor,
                    ),
                    const SizedBox(height: 8),
                    Text(
                      runtimeStr,
                      style: WatchTheme.monoMicro(
                        fontSize: 13,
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
              Expanded(child: _buildSubMetric('Current', ibat)),
            ],
          ),
          const SizedBox(height: 12),
          Row(
            children: [
              Expanded(child: _buildSubMetric('Instant Power', pwr)),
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
    final temp =
        live != null ? '${live.tempC.toStringAsFixed(2)} °C' : '-- °C';
    final rh =
        live != null ? '${live.rhPct.toStringAsFixed(1)} %RH' : '-- %RH';
    final steps =
        live != null ? NumberFormat.decimalPattern().format(live.steps) : '--';
    final bootSeq =
        live != null ? '#${live.bootId} / ${live.nextSeq}' : '--';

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
