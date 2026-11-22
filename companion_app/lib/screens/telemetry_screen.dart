import 'package:fl_chart/fl_chart.dart';
import 'package:flutter/material.dart';
import 'package:intl/intl.dart';
import '../models/hasio_models.dart';
import '../services/hasio_ble_service.dart';

enum TelemetrySpan {
  h1('1H', Duration(hours: 1)),
  h6('6H', Duration(hours: 6)),
  h24('24H', Duration(hours: 24)),
  d7('7D', Duration(days: 7)),
  all('ALL', Duration(days: 3650));

  final String label;
  final Duration duration;
  const TelemetrySpan(this.label, this.duration);
}

class TelemetryScreen extends StatefulWidget {
  final HasioBleService ble;

  const TelemetryScreen({super.key, required this.ble});

  @override
  State<TelemetryScreen> createState() => _TelemetryScreenState();
}

class _TelemetryScreenState extends State<TelemetryScreen> {
  TelemetrySpan _span = TelemetrySpan.h6;
  int _subTab = 0; // 0 = Charts, 1 = Raw .jsonl Browser

  @override
  Widget build(BuildContext context) {
    final allRecords = widget.ble.logRecords;
    final cutoff = DateTime.now().subtract(_span.duration);
    final sensorPts = allRecords
        .where((r) =>
            r.type == 'sensor' &&
            (_span == TelemetrySpan.all || r.dateTime.isAfter(cutoff)))
        .toList();

    final drain = widget.ble.computeDischargeStats(_span.duration);

    return Column(
      children: [
        _buildSyncToolbar(context, allRecords.length),
        Padding(
          padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 6),
          child: Row(
            children: [
              SegmentedButton<int>(
                segments: const [
                  ButtonSegment(value: 0, label: Text('Charts'), icon: Icon(Icons.show_chart, size: 16)),
                  ButtonSegment(value: 1, label: Text('Raw .jsonl'), icon: Icon(Icons.list_alt, size: 16)),
                ],
                selected: {_subTab},
                onSelectionChanged: (s) => setState(() => _subTab = s.first),
              ),
              const Spacer(),
              Wrap(
                spacing: 4,
                children: TelemetrySpan.values.map((s) {
                  final sel = s == _span;
                  return ChoiceChip(
                    label: Text(s.label, style: const TextStyle(fontSize: 11.5)),
                    selected: sel,
                    visualDensity: VisualDensity.compact,
                    onSelected: (_) => setState(() => _span = s),
                  );
                }).toList(),
              ),
            ],
          ),
        ),
        Expanded(
          child: _subTab == 0
              ? _buildChartsList(context, sensorPts, drain)
              : _buildRawJsonlList(context, allRecords),
        ),
      ],
    );
  }

  Widget _buildSyncToolbar(BuildContext context, int totalCount) {
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 10),
      color: Colors.white.withValues(alpha: 0.04),
      child: Row(
        children: [
          const Icon(Icons.sd_storage_outlined, size: 20, color: Color(0xFF38BDF8)),
          const SizedBox(width: 8),
          Expanded(
            child: Text(
              widget.ble.syncInProgress
                  ? 'Syncing /lfs/*.jsonl... (+${widget.ble.syncReceivedThisRun} records)'
                  : '$totalCount records cached from watch LittleFS',
              style: const TextStyle(fontSize: 13, fontWeight: FontWeight.w600),
            ),
          ),
          if (totalCount == 0 && !widget.ble.isConnected)
            TextButton.icon(
              onPressed: widget.ble.loadDemoSampleData,
              icon: const Icon(Icons.science_outlined, size: 16),
              label: const Text('Demo Data'),
            ),
          const SizedBox(width: 6),
          FilledButton.tonalIcon(
            onPressed: widget.ble.syncInProgress
                ? null
                : () => widget.ble.syncLogsIncremental(),
            icon: const Icon(Icons.sync, size: 16),
            label: const Text('Sync Now'),
          ),
        ],
      ),
    );
  }

  Widget _buildChartsList(
    BuildContext context,
    List<HasioLogRecord> pts,
    ({double avgCurrentUa, double avgPowerMw, double hoursCovered}) drain,
  ) {
    if (pts.isEmpty) {
      return Center(
        child: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            const Icon(Icons.timeline, size: 48, color: Colors.white38),
            const SizedBox(height: 12),
            const Text('No telemetry records in selected time range.'),
            const SizedBox(height: 12),
            FilledButton.tonalIcon(
              onPressed: widget.ble.isConnected
                  ? () => widget.ble.syncLogsIncremental(fullResync: true)
                  : widget.ble.loadDemoSampleData,
              icon: const Icon(Icons.download),
              label: Text(
                widget.ble.isConnected ? 'Sync All from Watch' : 'Load Sample Telemetry',
              ),
            ),
          ],
        ),
      );
    }

    final totalStepsInWindow = pts.fold<int>(
      0,
      (acc, r) => acc + (r.stepsDelta ?? 0),
    );

    return ListView(
      padding: const EdgeInsets.all(16),
      children: [
        _buildChartCard(
          title: 'BATTERY SoC (%) & VBAT — '
              '${drain.avgCurrentUa > 0 ? "AVG DRAIN: ${drain.avgCurrentUa.toStringAsFixed(0)} µA (${drain.avgPowerMw.toStringAsFixed(2)} mW)" : "NO DISCHARGE SLOPE"}',
          color: const Color(0xFF22C55E),
          pts: pts,
          valueSelector: (r) => r.socPct?.toDouble(),
          unit: '%',
        ),
        const SizedBox(height: 14),
        _buildChartCard(
          title: 'BATTERY VOLTAGE (mV)',
          color: const Color(0xFFEAB308),
          pts: pts,
          valueSelector: (r) => r.vbatMv?.toDouble(),
          unit: 'mV',
        ),
        const SizedBox(height: 14),
        _buildChartCard(
          title: 'TEMPERATURE (°C — SHT41)',
          color: const Color(0xFFEF4444),
          pts: pts,
          valueSelector: (r) => r.tempC,
          unit: '°C',
        ),
        const SizedBox(height: 14),
        _buildChartCard(
          title: 'RELATIVE HUMIDITY (%RH — SHT41)',
          color: const Color(0xFF38BDF8),
          pts: pts,
          valueSelector: (r) => r.rhPct,
          unit: '%',
        ),
        const SizedBox(height: 14),
        _buildChartCard(
          title: 'STEPS PER INTERVAL (WINDOW TOTAL: $totalStepsInWindow STEPS)',
          color: const Color(0xFFA855F7),
          pts: pts,
          valueSelector: (r) => r.stepsDelta?.toDouble(),
          unit: 'steps',
        ),
      ],
    );
  }

  Widget _buildChartCard({
    required String title,
    required Color color,
    required List<HasioLogRecord> pts,
    required double? Function(HasioLogRecord) valueSelector,
    required String unit,
  }) {
    final spots = <FlSpot>[];
    double minY = double.infinity;
    double maxY = double.negativeInfinity;

    for (int i = 0; i < pts.length; i++) {
      final v = valueSelector(pts[i]);
      if (v == null) continue;
      spots.add(FlSpot(i.toDouble(), v));
      if (v < minY) minY = v;
      if (v > maxY) maxY = v;
    }

    if (spots.isEmpty) {
      return const SizedBox.shrink();
    }

    if ((maxY - minY) < 1.0) {
      minY -= 1.0;
      maxY += 1.0;
    } else {
      final pad = (maxY - minY) * 0.12;
      minY -= pad;
      maxY += pad;
    }

    final latestVal = spots.last.y;

    return Card(
      child: Padding(
        padding: const EdgeInsets.all(14),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              mainAxisAlignment: MainAxisAlignment.spaceBetween,
              children: [
                Expanded(
                  child: Text(
                    title,
                    style: const TextStyle(
                      fontWeight: FontWeight.bold,
                      fontSize: 12.5,
                    ),
                  ),
                ),
                Text(
                  '${latestVal.toStringAsFixed(1)} $unit',
                  style: TextStyle(
                    color: color,
                    fontWeight: FontWeight.w800,
                    fontSize: 13.5,
                  ),
                ),
              ],
            ),
            const SizedBox(height: 12),
            SizedBox(
              height: 140,
              child: LineChart(
                LineChartData(
                  minY: minY,
                  maxY: maxY,
                  gridData: const FlGridData(show: true),
                  titlesData: const FlTitlesData(
                    topTitles: AxisTitles(sideTitles: SideTitles(showTitles: false)),
                    rightTitles: AxisTitles(sideTitles: SideTitles(showTitles: false)),
                    bottomTitles: AxisTitles(sideTitles: SideTitles(showTitles: false)),
                  ),
                  borderData: FlBorderData(show: true),
                  lineBarsData: [
                    LineChartBarData(
                      spots: spots,
                      isCurved: false,
                      color: color,
                      barWidth: 2.2,
                      dotData: const FlDotData(show: false),
                      belowBarData: BarAreaData(
                        show: true,
                        color: color.withValues(alpha: 0.12),
                      ),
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

  Widget _buildRawJsonlList(BuildContext context, List<HasioLogRecord> records) {
    final reversed = records.reversed.toList();
    return ListView.separated(
      padding: const EdgeInsets.all(12),
      itemCount: reversed.length,
      separatorBuilder: (_, __) => const Divider(height: 1),
      itemBuilder: (context, idx) {
        final r = reversed[idx];
        final ts = DateFormat('yyyy-MM-dd HH:mm:ss').format(r.dateTime);
        return ListTile(
          dense: true,
          title: Text(
            'boot #${r.bootId} • seq ${r.seq} • ${r.type.toUpperCase()} ($ts)',
            style: const TextStyle(fontWeight: FontWeight.bold, fontSize: 12.5),
          ),
          subtitle: Text(
            r.rawJson,
            style: const TextStyle(fontFamily: 'monospace', fontSize: 11.5),
          ),
        );
      },
    );
  }
}
