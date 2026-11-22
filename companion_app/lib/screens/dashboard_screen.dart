import 'package:fl_chart/fl_chart.dart';
import 'package:flutter/material.dart';
import 'package:intl/intl.dart';
import '../models/hasio_models.dart';
import '../services/hasio_ble_service.dart';

class DashboardScreen extends StatelessWidget {
  final HasioBleService ble;

  const DashboardScreen({super.key, required this.ble});

  @override
  Widget build(BuildContext context) {
    final live = ble.live;
    final discharge24h = ble.computeDischargeStats(const Duration(hours: 24));

    return ListView(
      padding: const EdgeInsets.all(16),
      children: [
        _buildConnectionCard(context, live),
        const SizedBox(height: 14),
        _buildFindMyWatchCard(context, live),
        const SizedBox(height: 14),
        _buildBatteryPowerCard(context, live, discharge24h),
        const SizedBox(height: 14),
        _buildLiveSensorsCard(context, live),
        const SizedBox(height: 14),
        if (ble.rssiHistory.length >= 2) _buildMiniRssiChartCard(context),
      ],
    );
  }

  Widget _buildConnectionCard(BuildContext context, HasioLiveTelemetry? live) {
    final (statusText, statusColor, statusIcon) = switch (ble.stage) {
      HasioConnectionStage.connected => (
        'CONNECTED',
        const Color(0xFF22C55E),
        Icons.bluetooth_connected,
      ),
      HasioConnectionStage.autoReconnecting => (
        'AUTO-RECONNECTING (IN RANGE WATCH)',
        const Color(0xFFEAB308),
        Icons.bluetooth_searching,
      ),
      HasioConnectionStage.scanning => (
        'SCANNING FOR SW-rev13...',
        const Color(0xFF38BDF8),
        Icons.radar,
      ),
      HasioConnectionStage.connecting => (
        'CONNECTING...',
        const Color(0xFF38BDF8),
        Icons.bluetooth_audio,
      ),
      HasioConnectionStage.disconnected => (
        'DISCONNECTED',
        const Color(0xFFEF4444),
        Icons.bluetooth_disabled,
      ),
    };

    return Card(
      child: Padding(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              children: [
                Container(
                  padding: const EdgeInsets.all(10),
                  decoration: BoxDecoration(
                    color: statusColor.withValues(alpha: 0.15),
                    borderRadius: BorderRadius.circular(12),
                  ),
                  child: Icon(statusIcon, color: statusColor, size: 26),
                ),
                const SizedBox(width: 12),
                Expanded(
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text(
                        'Hasio SW-rev13 (${ble.deviceLabel})',
                        style: const TextStyle(
                          fontWeight: FontWeight.bold,
                          fontSize: 16,
                        ),
                      ),
                      const SizedBox(height: 2),
                      Text(
                        statusText,
                        style: TextStyle(
                          color: statusColor,
                          fontWeight: FontWeight.w700,
                          fontSize: 12.5,
                        ),
                      ),
                    ],
                  ),
                ),
                if (ble.isConnected)
                  FilledButton.tonalIcon(
                    onPressed: ble.requestTelemetrySnapshot,
                    icon: const Icon(Icons.refresh, size: 18),
                    label: const Text('Poll'),
                  )
                else
                  FilledButton.icon(
                    onPressed: ble.startScanOrAutoConnect,
                    icon: const Icon(Icons.bluetooth_searching, size: 18),
                    label: const Text('Connect'),
                  ),
              ],
            ),
            const Divider(height: 24),
            Row(
              mainAxisAlignment: MainAxisAlignment.spaceBetween,
              children: [
                _metricChip(
                  'RSSI',
                  live != null && live.rssiDbm > -120
                      ? '${live.rssiDbm} dBm'
                      : '-- dBm',
                ),
                _metricChip(
                  'LINK INT',
                  live != null && live.connIntervalMs > 0
                      ? '${live.connIntervalMs} ms (lat ${live.connLatency})'
                      : '-- ms',
                ),
                _metricChip(
                  'CTS SYNC',
                  ble.lastCtsSync != null
                      ? DateFormat('HH:mm:ss').format(ble.lastCtsSync!)
                      : 'Pending',
                ),
              ],
            ),
            const SizedBox(height: 8),
            SwitchListTile(
              contentPadding: EdgeInsets.zero,
              dense: true,
              title: const Text(
                'Always Auto-Reconnect in Background',
                style: TextStyle(fontWeight: FontWeight.w600, fontSize: 13.5),
              ),
              subtitle: const Text(
                'Uses Android autoConnect & BLE bonding when watch returns in range',
                style: TextStyle(fontSize: 11.5),
              ),
              value: ble.autoReconnect,
              onChanged: ble.setAutoReconnect,
            ),
          ],
        ),
      ),
    );
  }

  Widget _buildFindMyWatchCard(BuildContext context, HasioLiveTelemetry? live) {
    final isRinging = live?.findingWatch ?? false;

    return Card(
      color: isRinging
          ? const Color(0xFFEF4444).withValues(alpha: 0.18)
          : null,
      child: Padding(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              children: [
                Icon(
                  isRinging ? Icons.notifications_active : Icons.travel_explore,
                  color: isRinging
                      ? const Color(0xFFEF4444)
                      : const Color(0xFFFACC15),
                ),
                const SizedBox(width: 10),
                const Expanded(
                  child: Text(
                    'FIND MY WATCH (50% DUTY MAX BUZZER + LEDS)',
                    style: TextStyle(
                      fontWeight: FontWeight.bold,
                      fontSize: 13.5,
                      letterSpacing: 0.5,
                    ),
                  ),
                ),
              ],
            ),
            const SizedBox(height: 12),
            DropdownButtonFormField<HasioTune>(
              initialValue: ble.selectedFindTune,
              decoration: const InputDecoration(
                labelText: 'Alarm Tune',
                border: OutlineInputBorder(),
                isDense: true,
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
            const SizedBox(height: 12),
            Row(
              children: [
                Expanded(
                  child: FilledButton.icon(
                    style: FilledButton.styleFrom(
                      backgroundColor: isRinging
                          ? const Color(0xFFEF4444)
                          : const Color(0xFFEAB308),
                      foregroundColor: Colors.black,
                      padding: const EdgeInsets.symmetric(vertical: 13),
                    ),
                    onPressed: isRinging
                        ? ble.stopFindMyWatch
                        : ble.triggerFindMyWatch,
                    icon: Icon(
                      isRinging ? Icons.stop_circle : Icons.volume_up_rounded,
                    ),
                    label: Text(
                      isRinging ? 'STOP WATCH ALARM' : 'RING WATCH LOUDLY',
                      style: const TextStyle(fontWeight: FontWeight.w800),
                    ),
                  ),
                ),
                const SizedBox(width: 10),
                OutlinedButton.icon(
                  style: OutlinedButton.styleFrom(
                    padding: const EdgeInsets.symmetric(
                      vertical: 13,
                      horizontal: 14,
                    ),
                  ),
                  onPressed: ble.triggerBacklight5s,
                  icon: const Icon(Icons.lightbulb_outline, size: 18),
                  label: const Text('5s LED'),
                ),
              ],
            ),
          ],
        ),
      ),
    );
  }

  Widget _buildBatteryPowerCard(
    BuildContext context,
    HasioLiveTelemetry? live,
    ({double avgCurrentUa, double avgPowerMw, double hoursCovered}) discharge24h,
  ) {
    final soc = live?.socPct ?? 0.0;
    final vbat = live?.vbatV ?? 0.0;
    final ibatMa = live?.ibatMa ?? 0.0;
    final pwrMw = live?.powerMw ?? 0.0;

    return Card(
      child: Padding(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              mainAxisAlignment: MainAxisAlignment.spaceBetween,
              children: [
                const Row(
                  children: [
                    Icon(Icons.battery_charging_full, color: Color(0xFF22C55E)),
                    SizedBox(width: 8),
                    Text(
                      'BATTERY & POWER TELEMETRY (nPM1300 EKF)',
                      style: TextStyle(
                        fontWeight: FontWeight.bold,
                        fontSize: 13.5,
                      ),
                    ),
                  ],
                ),
                Container(
                  padding: const EdgeInsets.symmetric(
                    horizontal: 8,
                    vertical: 3,
                  ),
                  decoration: BoxDecoration(
                    color: const Color(0xFF22C55E).withValues(alpha: 0.18),
                    borderRadius: BorderRadius.circular(8),
                  ),
                  child: Text(
                    live?.chgStateLabel ?? 'NO DATA',
                    style: const TextStyle(
                      color: Color(0xFF22C55E),
                      fontWeight: FontWeight.bold,
                      fontSize: 11.5,
                    ),
                  ),
                ),
              ],
            ),
            const SizedBox(height: 14),
            Row(
              children: [
                Text(
                  live != null ? '${soc.toStringAsFixed(1)}%' : '--.-%',
                  style: const TextStyle(
                    fontSize: 34,
                    fontWeight: FontWeight.w900,
                  ),
                ),
                const SizedBox(width: 16),
                Expanded(
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      ClipRRect(
                        borderRadius: BorderRadius.circular(6),
                        child: LinearProgressIndicator(
                          value: (soc / 100.0).clamp(0.0, 1.0),
                          minHeight: 12,
                          color: soc < 15
                              ? const Color(0xFFEF4444)
                              : const Color(0xFF22C55E),
                        ),
                      ),
                      const SizedBox(height: 6),
                      Text(
                        live != null
                            ? 'SoH: ${live.sohPct.toStringAsFixed(1)}%  •  '
                                '${live.tteMin > 0 ? "TTE: ${(live.tteMin / 60).toStringAsFixed(1)}h" : "USB / Standby"}'
                            : 'Connect watch or load demo data',
                        style: const TextStyle(
                          fontSize: 12,
                          color: Colors.white70,
                        ),
                      ),
                    ],
                  ),
                ),
              ],
            ),
            const Divider(height: 24),
            Row(
              mainAxisAlignment: MainAxisAlignment.spaceBetween,
              children: [
                _metricChip(
                  'VOLTAGE',
                  live != null ? '${vbat.toStringAsFixed(3)} V' : '-- V',
                ),
                _metricChip(
                  'INST CURRENT',
                  live != null
                      ? '${ibatMa >= 0 ? "+" : ""}${ibatMa.toStringAsFixed(2)} mA'
                      : '-- mA',
                ),
                _metricChip(
                  'INST POWER',
                  live != null ? '${pwrMw.toStringAsFixed(2)} mW' : '-- mW',
                ),
                _metricChip(
                  'AVG DRAIN (LOG)',
                  discharge24h.avgCurrentUa > 0
                      ? '${discharge24h.avgCurrentUa.toStringAsFixed(0)} µA'
                      : '-- µA',
                ),
              ],
            ),
          ],
        ),
      ),
    );
  }

  Widget _buildLiveSensorsCard(BuildContext context, HasioLiveTelemetry? live) {
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            const Text(
              'LIVE WATCH SENSORS & FLASH STORAGE',
              style: TextStyle(fontWeight: FontWeight.bold, fontSize: 13.5),
            ),
            const SizedBox(height: 12),
            Row(
              mainAxisAlignment: MainAxisAlignment.spaceBetween,
              children: [
                _metricChip(
                  'TEMP (SHT41)',
                  live != null ? '${live.tempC.toStringAsFixed(2)} °C' : '-- °C',
                ),
                _metricChip(
                  'HUMIDITY',
                  live != null ? '${live.rhPct.toStringAsFixed(1)} %RH' : '-- %',
                ),
                _metricChip(
                  'STEPS TODAY',
                  live != null ? '${live.steps}' : '--',
                ),
                _metricChip(
                  'BOOT / SEQ',
                  live != null ? '#${live.bootId} / ${live.nextSeq}' : '--',
                ),
              ],
            ),
          ],
        ),
      ),
    );
  }

  Widget _buildMiniRssiChartCard(BuildContext context) {
    final pts = ble.rssiHistory;
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Text(
              'LIVE BLE SIGNAL STRENGTH (${pts.last} dBm)',
              style: const TextStyle(fontWeight: FontWeight.bold, fontSize: 13.5),
            ),
            const SizedBox(height: 12),
            SizedBox(
              height: 110,
              child: LineChart(
                LineChartData(
                  minY: -100,
                  maxY: -35,
                  gridData: const FlGridData(show: true),
                  titlesData: const FlTitlesData(
                    topTitles: AxisTitles(sideTitles: SideTitles(showTitles: false)),
                    rightTitles: AxisTitles(sideTitles: SideTitles(showTitles: false)),
                    bottomTitles: AxisTitles(sideTitles: SideTitles(showTitles: false)),
                  ),
                  borderData: FlBorderData(show: true),
                  lineBarsData: [
                    LineChartBarData(
                      spots: [
                        for (int i = 0; i < pts.length; i++)
                          FlSpot(i.toDouble(), pts[i].toDouble()),
                      ],
                      isCurved: false,
                      color: const Color(0xFF38BDF8),
                      barWidth: 2.5,
                      dotData: const FlDotData(show: false),
                    ),
                  ],
                ),
              ),
            ),
          ],
        ),
      ),
    );
  }

  Widget _metricChip(String label, String value) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Text(
          label,
          style: const TextStyle(
            fontSize: 10.5,
            color: Colors.white54,
            fontWeight: FontWeight.w600,
          ),
        ),
        const SizedBox(height: 2),
        Text(
          value,
          style: const TextStyle(
            fontSize: 14,
            fontWeight: FontWeight.bold,
          ),
        ),
      ],
    );
  }
}
