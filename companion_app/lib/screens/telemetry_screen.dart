import 'package:fl_chart/fl_chart.dart';
import 'package:flutter/material.dart';
import 'package:intl/intl.dart';
import 'package:lucide_icons_flutter/lucide_icons.dart';
import '../models/hasio_models.dart';
import '../services/hasio_ble_service.dart';
import '../theme/app_theme.dart';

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
        const Divider(height: 1),
        _buildFilterStrip(),
        const Divider(height: 1),
        Expanded(
          child: _subTab == 0
              ? _buildChartsList(context, sensorPts, drain)
              : _buildRawJsonlList(context, allRecords),
        ),
      ],
    );
  }

  Widget _buildSyncToolbar(BuildContext context, int totalCount) {
    final syncing = widget.ble.syncInProgress;

    return Container(
      color: WatchTheme.surface,
      padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 10),
      child: Row(
        children: [
          HardwareStatusDot(
            color: syncing
                ? WatchTheme.accentAmber
                : (totalCount > 0 ? WatchTheme.plotBlue : WatchTheme.textDim),
          ),
          const SizedBox(width: 10),
          Expanded(
            child: Text(
              syncing
                  ? 'SYNCING // +${widget.ble.syncReceivedThisRun} RECORDS'
                  : '$totalCount RECORDS CACHED (/LFS/*.JSONL)',
              overflow: TextOverflow.ellipsis,
              style: WatchTheme.monoMicro(
                fontSize: 14,
                fontWeight: FontWeight.w700,
                color: WatchTheme.textPrimary,
              ),
            ),
          ),
          if (totalCount == 0 && !widget.ble.isConnected) ...[
            HardwareSegmentButton(
              label: 'DEMO',
              icon: LucideIcons.cpu,
              onTap: widget.ble.loadDemoSampleData,
            ),
            const SizedBox(width: 6),
          ],
          HardwareSegmentButton(
            label: syncing ? 'SYNCING' : 'SYNC',
            icon: LucideIcons.refreshCw,
            selected: !syncing,
            onTap: syncing ? null : () => widget.ble.syncLogsIncremental(),
          ),
        ],
      ),
    );
  }

  Widget _buildFilterStrip() {
    return Container(
      color: WatchTheme.surfaceSubtle,
      padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 10),
      child: SingleChildScrollView(
        scrollDirection: Axis.horizontal,
        child: Row(
          children: [
            HardwareSegmentButton(
              label: 'CHARTS',
              icon: LucideIcons.chartLine,
              selected: _subTab == 0,
              onTap: () => setState(() => _subTab = 0),
            ),
            const SizedBox(width: 6),
            HardwareSegmentButton(
              label: 'JSONL',
              icon: LucideIcons.fileCode,
              selected: _subTab == 1,
              onTap: () => setState(() => _subTab = 1),
            ),
            const SizedBox(width: 14),
            for (int i = 0; i < TelemetrySpan.values.length; i++) ...[
              if (i > 0) const SizedBox(width: 5),
              HardwareSegmentButton(
                label: TelemetrySpan.values[i].label,
                selected: _span == TelemetrySpan.values[i],
                padding: const EdgeInsets.symmetric(
                  horizontal: 10,
                  vertical: 8,
                ),
                onTap: () => setState(() => _span = TelemetrySpan.values[i]),
              ),
            ],
          ],
        ),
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
        child: Padding(
          padding: const EdgeInsets.all(24),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            children: [
              const Icon(
                LucideIcons.database,
                size: 28,
                color: WatchTheme.textMuted,
              ),
              const SizedBox(height: 12),
              Text(
                'NO TELEMETRY IN ${_span.label} WINDOW',
                style: WatchTheme.label(fontSize: 15),
              ),
              const SizedBox(height: 16),
              FilledButton.icon(
                onPressed: widget.ble.isConnected
                    ? () => widget.ble.syncLogsIncremental(fullResync: true)
                    : widget.ble.loadDemoSampleData,
                icon: const Icon(LucideIcons.download, size: 18),
                label: Text(
                  widget.ble.isConnected
                      ? 'SYNC ALL FROM WATCH'
                      : 'LOAD SAMPLE TELEMETRY',
                ),
              ),
            ],
          ),
        ),
      );
    }

    final totalStepsInWindow = pts.fold<int>(
      0,
      (acc, r) => acc + (r.stepsDelta ?? 0),
    );

    final drainLabel = drain.avgCurrentUa > 0
        ? 'AVG ${drain.avgCurrentUa.toStringAsFixed(0)} µA'
        : 'NO SLOPE';

    return ListView(
      padding: const EdgeInsets.all(14),
      children: [
        _buildChartTile(
          title: 'BATTERY SoC (%) • $drainLabel',
          pts: pts,
          valueSelector: (r) => r.socPct?.toDouble(),
          unit: '%',
          decimals: 0,
        ),
        const SizedBox(height: 12),
        _buildChartTile(
          title: 'BATTERY VOLTAGE (mV)',
          pts: pts,
          valueSelector: (r) => r.vbatMv?.toDouble(),
          unit: 'mV',
          decimals: 0,
        ),
        const SizedBox(height: 12),
        _buildChartTile(
          title: 'TEMPERATURE (°C • SHT41)',
          pts: pts,
          valueSelector: (r) => r.tempC,
          unit: '°C',
          decimals: 2,
        ),
        const SizedBox(height: 12),
        _buildChartTile(
          title: 'RELATIVE HUMIDITY (%RH • SHT41)',
          pts: pts,
          valueSelector: (r) => r.rhPct,
          unit: '%',
          decimals: 1,
        ),
        const SizedBox(height: 12),
        _buildChartTile(
          title: 'STEPS / MIN (TOTAL: $totalStepsInWindow)',
          pts: pts,
          valueSelector: (r) => r.stepsDelta?.toDouble(),
          unit: 'st',
          decimals: 0,
        ),
      ],
    );
  }

  Widget _buildChartTile({
    required String title,
    required List<HasioLogRecord> pts,
    required double? Function(HasioLogRecord) valueSelector,
    required String unit,
    required int decimals,
  }) {
    final spots = <FlSpot>[];
    final validRecords = <HasioLogRecord>[];
    double rawMin = double.infinity;
    double rawMax = double.negativeInfinity;

    for (int i = 0; i < pts.length; i++) {
      final v = valueSelector(pts[i]);
      if (v == null) continue;
      final idx = validRecords.length;
      validRecords.add(pts[i]);
      spots.add(FlSpot(idx.toDouble(), v));
      if (v < rawMin) rawMin = v;
      if (v > rawMax) rawMax = v;
    }

    if (spots.isEmpty) {
      return const SizedBox.shrink();
    }

    double minY = rawMin;
    double maxY = rawMax;
    if ((maxY - minY) < 1.0) {
      minY -= 1.0;
      maxY += 1.0;
    } else {
      final pad = (maxY - minY) * 0.14;
      minY -= pad;
      maxY += pad;
    }

    final yInterval = ((maxY - minY) / 4.0).clamp(0.25, 10000.0);
    final xMax = (spots.length - 1).toDouble().clamp(1.0, 100000.0);
    final xInterval = (xMax / 4.0).clamp(1.0, 25000.0);
    final latestVal = spots.last.y;

    return FlatTile(
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            mainAxisAlignment: MainAxisAlignment.spaceBetween,
            children: [
              Expanded(
                child: Text(
                  title,
                  overflow: TextOverflow.ellipsis,
                  style: WatchTheme.label(fontSize: 14),
                ),
              ),
              const SizedBox(width: 8),
              Text(
                '${latestVal.toStringAsFixed(decimals)} $unit',
                style: WatchTheme.monoValue(
                  fontSize: 18,
                  color: WatchTheme.plotBlue,
                ),
              ),
            ],
          ),
          const SizedBox(height: 4),
          Row(
            mainAxisAlignment: MainAxisAlignment.spaceBetween,
            children: [
              Text(
                '${spots.length} SAMPLES',
                style: WatchTheme.monoMicro(
                  fontSize: 12.5,
                  color: WatchTheme.textMuted,
                ),
              ),
              Text(
                'MIN ${rawMin.toStringAsFixed(decimals)} $unit  •  MAX ${rawMax.toStringAsFixed(decimals)} $unit',
                style: WatchTheme.monoMicro(
                  fontSize: 12.5,
                  color: WatchTheme.textMuted,
                ),
              ),
            ],
          ),
          const SizedBox(height: 12),
          SizedBox(
            height: 165,
            child: LineChart(
              LineChartData(
                minX: 0,
                maxX: xMax,
                minY: minY,
                maxY: maxY,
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
                      getTitlesWidget: (val, meta) {
                        if (val <= minY + yInterval * 0.1 ||
                            val >= maxY - yInterval * 0.1) {
                          return const SizedBox.shrink();
                        }
                        return Text(
                          val.toStringAsFixed(decimals),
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
                        final idx =
                            val.round().clamp(0, validRecords.length - 1);
                        final dt = validRecords[idx].dateTime;
                        return Padding(
                          padding: const EdgeInsets.only(top: 6),
                          child: Text(
                            DateFormat('HH:mm').format(dt),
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
                    spots: spots,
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

  Widget _buildRawJsonlList(
    BuildContext context,
    List<HasioLogRecord> records,
  ) {
    final reversed = records.reversed.toList();
    if (reversed.isEmpty) {
      return Center(
        child: Text(
          'NO CACHED JSONL RECORDS',
          style: WatchTheme.label(fontSize: 15),
        ),
      );
    }

    return ListView.separated(
      padding: const EdgeInsets.all(14),
      itemCount: reversed.length,
      separatorBuilder: (_, __) => const SizedBox(height: 8),
      itemBuilder: (context, idx) {
        final r = reversed[idx];
        final ts = DateFormat('yyyy-MM-dd HH:mm:ss').format(r.dateTime);
        return FlatTile(
          padding: const EdgeInsets.all(12),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Row(
                children: [
                  Text(
                    'BOOT #${r.bootId} • SEQ ${r.seq} • ${r.type.toUpperCase()}',
                    style: WatchTheme.monoMicro(
                      fontSize: 13.5,
                      fontWeight: FontWeight.w700,
                      color: WatchTheme.plotBlue,
                    ),
                  ),
                  const Spacer(),
                  Text(
                    ts,
                    style: WatchTheme.monoMicro(
                      fontSize: 13,
                      color: WatchTheme.textMuted,
                    ),
                  ),
                ],
              ),
              const SizedBox(height: 6),
              Text(
                r.rawJson,
                style: WatchTheme.monoMicro(
                  fontSize: 13.5,
                  color: WatchTheme.textPrimary,
                  letterSpacing: 0.1,
                ),
              ),
            ],
          ),
        );
      },
    );
  }
}
