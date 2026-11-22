import 'package:fl_chart/fl_chart.dart';
import 'package:flutter/material.dart';
import 'package:intl/intl.dart';
import 'package:lucide_icons_flutter/lucide_icons.dart';
import '../models/hasio_models.dart';
import '../services/hasio_ble_service.dart';
import '../theme/app_theme.dart';

class DashboardScreen extends StatelessWidget {
  final HasioBleService ble;

  const DashboardScreen({super.key, required this.ble});

  @override
  Widget build(BuildContext context) {
    final live = ble.live;
    final discharge24h = ble.computeDischargeStats(const Duration(hours: 24));

    return ListView(
      padding: const EdgeInsets.all(14),
      children: [
        _buildConnectionTile(context, live),
        const SizedBox(height: 12),
        _buildBatteryPowerTile(context, live, discharge24h),
        const SizedBox(height: 12),
        _buildLiveSensorsTile(context, live),
        const SizedBox(height: 12),
        _buildTransducerTile(context, live),
        if (ble.rssiHistory.length >= 2) ...[
          const SizedBox(height: 12),
          _buildRssiChartTile(context),
        ],
      ],
    );
  }

  Widget _buildConnectionTile(BuildContext context, HasioLiveTelemetry? live) {
    final (stageLabel, dotColor) = switch (ble.stage) {
      HasioConnectionStage.connected => ('CONNECTED', WatchTheme.plotBlue),
      HasioConnectionStage.autoReconnecting => (
        'AUTO-RECONNECTING',
        WatchTheme.accentAmber,
      ),
      HasioConnectionStage.scanning => ('SCANNING...', WatchTheme.accentAmber),
      HasioConnectionStage.connecting => (
        'CONNECTING...',
        WatchTheme.accentAmber,
      ),
      HasioConnectionStage.disconnected => (
        'DISCONNECTED',
        WatchTheme.alertRed,
      ),
    };

    final rssiVal = (live != null && live.rssiDbm > -120)
        ? '${live.rssiDbm} dBm'
        : '-- dBm';
    final intVal = (live != null && live.connIntervalMs > 0)
        ? '${live.connIntervalMs} ms (lat ${live.connLatency})'
        : '-- ms';
    final ctsVal = ble.lastCtsSync != null
        ? DateFormat('HH:mm:ss').format(ble.lastCtsSync!)
        : 'Pending';

    return FlatTile(
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              HardwareStatusDot(color: dotColor, size: 10),
              const SizedBox(width: 10),
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Text(
                      'SW-REV13 (${ble.deviceLabel})',
                      overflow: TextOverflow.ellipsis,
                      style: WatchTheme.sans(
                        fontSize: 18,
                        fontWeight: FontWeight.w700,
                      ),
                    ),
                    const SizedBox(height: 2),
                    Text(
                      stageLabel,
                      style: WatchTheme.monoMicro(
                        fontSize: 14,
                        fontWeight: FontWeight.w700,
                        color: dotColor,
                      ),
                    ),
                  ],
                ),
              ),
              HardwareSegmentButton(
                label: ble.isConnected ? 'POLL' : 'CONNECT',
                icon: ble.isConnected
                    ? LucideIcons.refreshCw
                    : LucideIcons.radio,
                selected: !ble.isConnected,
                onTap: ble.isConnected
                    ? ble.requestTelemetrySnapshot
                    : ble.startScanOrAutoConnect,
              ),
            ],
          ),
          const Padding(
            padding: EdgeInsets.symmetric(vertical: 14),
            child: Divider(height: 1),
          ),
          Row(
            children: [
              Expanded(child: _buildSubMetric('RSSI', rssiVal)),
              Expanded(child: _buildSubMetric('LINK INT', intVal)),
              Expanded(child: _buildSubMetric('CTS SYNC', ctsVal)),
            ],
          ),
          const Padding(
            padding: EdgeInsets.symmetric(vertical: 12),
            child: Divider(height: 1),
          ),
          GestureDetector(
            behavior: HitTestBehavior.opaque,
            onTap: () => ble.setAutoReconnect(!ble.autoReconnect),
            child: Row(
              mainAxisAlignment: MainAxisAlignment.spaceBetween,
              children: [
                Expanded(
                  child: Text(
                    'AUTO-RECONNECT IN BACKGROUND',
                    style: WatchTheme.label(
                      fontSize: 13.5,
                      color: WatchTheme.textPrimary,
                    ),
                  ),
                ),
                Container(
                  width: 40,
                  height: 22,
                  padding: const EdgeInsets.all(2),
                  decoration: BoxDecoration(
                    color: ble.autoReconnect
                        ? WatchTheme.plotBlue
                        : WatchTheme.surfaceSubtle,
                    borderRadius: BorderRadius.circular(4),
                    border: Border.all(
                      color: ble.autoReconnect
                          ? WatchTheme.plotBlue
                          : WatchTheme.border,
                      width: 1,
                    ),
                  ),
                  alignment: ble.autoReconnect
                      ? Alignment.centerRight
                      : Alignment.centerLeft,
                  child: Container(
                    width: 16,
                    height: 16,
                    decoration: BoxDecoration(
                      color: Colors.white,
                      borderRadius: BorderRadius.circular(2.5),
                    ),
                  ),
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildBatteryPowerTile(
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

    return FlatTile(
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            mainAxisAlignment: MainAxisAlignment.spaceBetween,
            children: [
              Text(
                'BATTERY & POWER (NPM1300 EKF)',
                style: WatchTheme.label(fontSize: 14),
              ),
              Container(
                padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 3),
                decoration: BoxDecoration(
                  color: WatchTheme.surfaceSubtle,
                  borderRadius: BorderRadius.circular(4),
                  border: Border.all(color: WatchTheme.border, width: 1),
                ),
                child: Text(
                  live?.chgStateLabel ?? 'NO DATA',
                  style: WatchTheme.monoMicro(
                    fontSize: 13,
                    fontWeight: FontWeight.w700,
                    color: WatchTheme.textPrimary,
                  ),
                ),
              ),
            ],
          ),
          const SizedBox(height: 12),
          Row(
            crossAxisAlignment: CrossAxisAlignment.center,
            children: [
              Text(
                live != null ? '${soc.toStringAsFixed(1)}%' : '--.-%',
                style: WatchTheme.monoHero(
                  fontSize: 44,
                  color: lowBatt
                      ? WatchTheme.alertRed
                      : WatchTheme.textPrimary,
                ),
              ),
              const SizedBox(width: 16),
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Container(
                      height: 12,
                      decoration: BoxDecoration(
                        color: WatchTheme.surfaceSubtle,
                        borderRadius: BorderRadius.circular(3),
                        border: Border.all(color: WatchTheme.border, width: 1),
                      ),
                      child: FractionallySizedBox(
                        alignment: Alignment.centerLeft,
                        widthFactor:
                            live != null ? (soc / 100.0).clamp(0.0, 1.0) : 0.0,
                        child: Container(
                          decoration: BoxDecoration(
                            color: barColor,
                            borderRadius: BorderRadius.circular(2),
                          ),
                        ),
                      ),
                    ),
                    const SizedBox(height: 6),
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
              Expanded(child: _buildSubMetric('VOLTAGE', vbat)),
              Expanded(child: _buildSubMetric('CURRENT', ibat)),
            ],
          ),
          const SizedBox(height: 12),
          Row(
            children: [
              Expanded(child: _buildSubMetric('INST POWER', pwr)),
              Expanded(child: _buildSubMetric('24H AVG DRAIN', avgDrain)),
            ],
          ),
        ],
      ),
    );
  }

  Widget _buildLiveSensorsTile(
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

    return FlatTile(
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Text(
            'WATCH SENSORS & FLASH STORAGE',
            style: WatchTheme.label(fontSize: 14),
          ),
          const SizedBox(height: 12),
          Row(
            children: [
              Expanded(child: _buildSubMetric('TEMP (SHT41)', temp)),
              Expanded(child: _buildSubMetric('HUMIDITY', rh)),
            ],
          ),
          const SizedBox(height: 12),
          Row(
            children: [
              Expanded(child: _buildSubMetric('STEPS TODAY', steps)),
              Expanded(child: _buildSubMetric('BOOT / SEQ', bootSeq)),
            ],
          ),
        ],
      ),
    );
  }

  Widget _buildTransducerTile(BuildContext context, HasioLiveTelemetry? live) {
    final isRinging = live?.findingWatch ?? false;

    return FlatTile(
      backgroundColor:
          isRinging ? const Color(0xFFFFF1F1) : WatchTheme.surface,
      borderColor: isRinging ? WatchTheme.alertRed : WatchTheme.border,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Icon(
                isRinging ? LucideIcons.bellRing : LucideIcons.volume2,
                size: 18,
                color: isRinging
                    ? WatchTheme.alertRed
                    : WatchTheme.textMuted,
              ),
              const SizedBox(width: 8),
              Expanded(
                child: Text(
                  'FIND MY WATCH (BUZZER + CUTOUT LEDS)',
                  style: WatchTheme.label(
                    fontSize: 14,
                    color: isRinging
                        ? WatchTheme.alertRed
                        : WatchTheme.textMuted,
                  ),
                ),
              ),
            ],
          ),
          const SizedBox(height: 12),
          Container(
            padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 2),
            decoration: BoxDecoration(
              color: WatchTheme.bg,
              borderRadius: BorderRadius.circular(5),
              border: Border.all(color: WatchTheme.border, width: 1),
            ),
            child: DropdownButtonHideUnderline(
              child: DropdownButton<HasioTune>(
                value: ble.selectedFindTune,
                isExpanded: true,
                dropdownColor: WatchTheme.surface,
                icon: const Icon(
                  LucideIcons.chevronDown,
                  size: 18,
                  color: WatchTheme.textMuted,
                ),
                style: WatchTheme.monoMicro(
                  fontSize: 14.5,
                  fontWeight: FontWeight.w700,
                  color: WatchTheme.textPrimary,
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
            ),
          ),
          const SizedBox(height: 12),
          Row(
            children: [
              Expanded(
                child: FilledButton.icon(
                  style: FilledButton.styleFrom(
                    backgroundColor: isRinging
                        ? WatchTheme.alertRed
                        : WatchTheme.plotBlue,
                    foregroundColor: Colors.white,
                  ),
                  onPressed: isRinging
                      ? ble.stopFindMyWatch
                      : ble.triggerFindMyWatch,
                  icon: Icon(
                    isRinging ? LucideIcons.square : LucideIcons.volume2,
                    size: 18,
                  ),
                  label: Text(
                    isRinging ? 'STOP WATCH ALARM' : 'RING WATCH',
                  ),
                ),
              ),
              const SizedBox(width: 10),
              OutlinedButton.icon(
                onPressed: ble.triggerBacklight5s,
                icon: const Icon(
                  LucideIcons.sun,
                  size: 18,
                  color: WatchTheme.textPrimary,
                ),
                label: const Text('5S LED'),
              ),
            ],
          ),
        ],
      ),
    );
  }

  Widget _buildRssiChartTile(BuildContext context) {
    final pts = ble.rssiHistory;
    final xMax = (pts.length - 1).toDouble().clamp(1.0, 1000.0);
    final xInterval = (xMax / 4.0).clamp(1.0, 250.0);

    return FlatTile(
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            mainAxisAlignment: MainAxisAlignment.spaceBetween,
            children: [
              Text(
                'BLE SIGNAL STRENGTH (RSSI)',
                style: WatchTheme.label(fontSize: 14),
              ),
              Text(
                '${pts.last} dBm',
                style: WatchTheme.monoValue(
                  fontSize: 18,
                  color: WatchTheme.plotBlue,
                ),
              ),
            ],
          ),
          const SizedBox(height: 12),
          SizedBox(
            height: 155,
            child: LineChart(
              LineChartData(
                minX: 0,
                maxX: xMax,
                minY: -100,
                maxY: -35,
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
                      reservedSize: 44,
                      interval: 15,
                      getTitlesWidget: (val, meta) {
                        if (val < -95 || val > -40) {
                          return const SizedBox.shrink();
                        }
                        return Text(
                          '${val.toInt()}',
                          style: WatchTheme.monoMicro(fontSize: 12),
                        );
                      },
                    ),
                  ),
                  bottomTitles: AxisTitles(
                    sideTitles: SideTitles(
                      showTitles: true,
                      reservedSize: 24,
                      interval: xInterval,
                      getTitlesWidget: (val, meta) {
                        final samplesAgo = (pts.length - 1 - val.round());
                        return Padding(
                          padding: const EdgeInsets.only(top: 6),
                          child: Text(
                            samplesAgo <= 0 ? 'NOW' : '-$samplesAgo',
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
                        FlSpot(i.toDouble(), pts[i].toDouble()),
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
        ],
      ),
    );
  }

  Widget _buildSubMetric(String label, String value) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Text(
          label,
          style: WatchTheme.label(fontSize: 13),
        ),
        const SizedBox(height: 4),
        Text(
          value,
          overflow: TextOverflow.ellipsis,
          style: WatchTheme.monoValue(
            fontSize: 19,
            fontWeight: FontWeight.w700,
          ),
        ),
      ],
    );
  }
}
