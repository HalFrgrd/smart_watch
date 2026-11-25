import 'dart:convert';
import 'package:fl_chart/fl_chart.dart';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:intl/intl.dart';
import '../models/hasio_models.dart';
import '../services/hasio_ble_service.dart';
import '../theme/app_theme.dart';

enum TelemetrySpan {
  h1('1h', Duration(hours: 1)),
  h6('6h', Duration(hours: 6)),
  h24('24h', Duration(hours: 24)),
  d7('7d', Duration(days: 7)),
  all('All', Duration(days: 3650));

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
  int _subTab = 0; // 0 = Charts, 1 = Raw JSONL Browser
  final ScrollController _jsonlScrollCtrl = ScrollController();

  @override
  void dispose() {
    _jsonlScrollCtrl.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final allRecords = widget.ble.logRecords;
    final cutoff = DateTime.now().subtract(_span.duration);
    final sensorPts = allRecords
        .where((r) =>
            r.type == 'sensor' &&
            r.unixSec > 1700000000 &&
            (_span == TelemetrySpan.all || r.dateTime.isAfter(cutoff)))
        .toList()
      ..sort((a, b) => a.unixSec.compareTo(b.unixSec));

    final drain = widget.ble.computeDischargeStats(_span.duration);

    return Column(
      children: [
        Padding(
          padding: const EdgeInsets.fromLTRB(16, 8, 16, 8),
          child: _buildSyncCard(context, allRecords.length),
        ),
        Padding(
          padding: const EdgeInsets.fromLTRB(16, 0, 16, 8),
          child: _buildFilterControls(context),
        ),
        Expanded(
          child: _subTab == 0
              ? _buildChartsList(context, sensorPts, drain)
              : _buildRawJsonlList(context, allRecords),
        ),
      ],
    );
  }

  Widget _buildSyncCard(BuildContext context, int totalCount) {
    final syncing = widget.ble.syncInProgress;
    final lastTime = widget.ble.lastLogSyncTime;
    final showFullSync = _subTab == 1;
    final subtitleText = syncing
        ? 'Last synced ${DateFormat('HH:mm:ss').format(DateTime.now())} (+${widget.ble.syncReceivedThisRun} records)'
        : lastTime != null
            ? 'Last synced ${DateFormat('HH:mm:ss').format(lastTime)} (+${widget.ble.lastSyncCount} records)'
            : 'Synced from watch flash storage';

    return SettingsGroupCard(
      child: Column(
        mainAxisSize: MainAxisSize.min,
        children: [
          ListTile(
            contentPadding: const EdgeInsets.symmetric(
              horizontal: 16,
              vertical: 2,
            ),
            leading: const CircleAvatar(
              backgroundColor: Color(0xFFD3E3FD),
              foregroundColor: WatchTheme.plotBlue,
              child: Icon(Icons.storage_outlined),
            ),
            title: Text('$totalCount records cached'),
            subtitle: Text(subtitleText),
            trailing: showFullSync
                ? null
                : FilledButton.tonalIcon(
                    onPressed: syncing
                        ? null
                        : () => widget.ble.syncLogsIncremental(),
                    icon: syncing
                        ? const SizedBox(
                            width: 16,
                            height: 16,
                            child: CircularProgressIndicator(
                              strokeWidth: 2,
                              color: WatchTheme.plotBlue,
                            ),
                          )
                        : const Icon(Icons.refresh, size: 18),
                    label: Text(syncing ? 'Syncing' : 'Sync'),
                  ),
          ),
          if (showFullSync)
            Padding(
              padding: const EdgeInsets.fromLTRB(16, 0, 16, 12),
              child: Row(
                children: [
                  Expanded(
                    child: OutlinedButton.icon(
                      onPressed: syncing
                          ? null
                          : () => widget.ble.syncLogsIncremental(
                                fullResync: true,
                              ),
                      icon: const Icon(Icons.download, size: 18),
                      label: const Text('Full Sync'),
                    ),
                  ),
                  const SizedBox(width: 10),
                  Expanded(
                    child: FilledButton.tonalIcon(
                      onPressed: syncing
                          ? null
                          : () => widget.ble.syncLogsIncremental(),
                      icon: syncing
                          ? const SizedBox(
                              width: 16,
                              height: 16,
                              child: CircularProgressIndicator(
                                strokeWidth: 2,
                                color: WatchTheme.plotBlue,
                              ),
                            )
                          : const Icon(Icons.refresh, size: 18),
                      label: Text(syncing ? 'Syncing' : 'Sync'),
                    ),
                  ),
                ],
              ),
            ),
        ],
      ),
    );
  }

  Widget _buildFilterControls(BuildContext context) {
    return SingleChildScrollView(
      scrollDirection: Axis.horizontal,
      child: Row(
        children: [
          SegmentedButton<int>(
            showSelectedIcon: false,
            segments: const [
              ButtonSegment(
                value: 0,
                icon: Icon(Icons.show_chart, size: 18),
                label: Text('Charts'),
              ),
              ButtonSegment(
                value: 1,
                icon: Icon(Icons.data_object, size: 18),
                label: Text('JSONL'),
              ),
            ],
            selected: {_subTab},
            onSelectionChanged: (s) => setState(() => _subTab = s.first),
          ),
          const SizedBox(width: 12),
          for (int i = 0; i < TelemetrySpan.values.length; i++) ...[
            if (i > 0) const SizedBox(width: 6),
            ChoiceChip(
              label: Text(TelemetrySpan.values[i].label),
              selected: _span == TelemetrySpan.values[i],
              showCheckmark: false,
              onSelected: (_) =>
                  setState(() => _span = TelemetrySpan.values[i]),
            ),
          ],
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
        child: Padding(
          padding: const EdgeInsets.all(24),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            children: [
              const Icon(
                Icons.analytics_outlined,
                size: 36,
                color: WatchTheme.textMuted,
              ),
              const SizedBox(height: 12),
              Text(
                'No telemetry in ${_span.label} window',
                style: WatchTheme.label(fontSize: 15),
              ),
              const SizedBox(height: 16),
              if (widget.ble.isConnected)
                FilledButton.icon(
                  onPressed: () =>
                      widget.ble.syncLogsIncremental(fullResync: true),
                  icon: const Icon(Icons.download, size: 18),
                  label: const Text('Sync All from Watch'),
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
        ? 'Avg ${drain.avgCurrentUa.toStringAsFixed(0)} µA'
        : 'No slope';

    return ListView(
      padding: const EdgeInsets.fromLTRB(16, 4, 16, 24),
      children: [
        _buildChartCard(
          title: 'Battery SoC (%) • $drainLabel',
          pts: pts,
          valueSelector: (r) => r.socPct?.toDouble(),
          unit: '%',
          decimals: 0,
        ),
        const SizedBox(height: 12),
        _buildChartCard(
          title: 'Battery Voltage (mV)',
          pts: pts,
          valueSelector: (r) => r.vbatMv?.toDouble(),
          unit: 'mV',
          decimals: 0,
        ),
        const SizedBox(height: 12),
        _buildChartCard(
          title: 'Temperature (°C)',
          pts: pts,
          valueSelector: (r) => r.tempC,
          unit: '°C',
          decimals: 2,
        ),
        const SizedBox(height: 12),
        _buildChartCard(
          title: 'Relative Humidity (%RH)',
          pts: pts,
          valueSelector: (r) => r.rhPct,
          unit: '%',
          decimals: 1,
        ),
        const SizedBox(height: 12),
        _buildChartCard(
          title: 'Steps / min (Total: $totalStepsInWindow)',
          pts: pts,
          valueSelector: (r) => r.stepsDelta?.toDouble(),
          unit: 'st',
          decimals: 0,
        ),
      ],
    );
  }

  Widget _buildChartCard({
    required String title,
    required List<HasioLogRecord> pts,
    required double? Function(HasioLogRecord) valueSelector,
    required String unit,
    required int decimals,
  }) {
    final validRecords = <HasioLogRecord>[];
    final validValues = <double>[];
    double rawMin = double.infinity;
    double rawMax = double.negativeInfinity;

    for (int i = 0; i < pts.length; i++) {
      final v = valueSelector(pts[i]);
      if (v == null) continue;
      validRecords.add(pts[i]);
      validValues.add(v);
      if (v < rawMin) rawMin = v;
      if (v > rawMax) rawMax = v;
    }

    if (validRecords.isEmpty) {
      return const SizedBox.shrink();
    }

    // Plot X in true epoch milliseconds so each sample has an immutable physical
    // time coordinate. When new data arrives, the [minX, maxX] window pans
    // right and existing points translate purely horizontally to the left.
    final firstMs = validRecords.first.dateTime.millisecondsSinceEpoch.toDouble();
    final lastMs = validRecords.last.dateTime.millisecondsSinceEpoch.toDouble();
    final minX = firstMs;
    final maxX = (lastMs > firstMs) ? lastMs : (firstMs + 60000.0);
    final xInterval = _pickCleanTimeIntervalMs(maxX - minX);

    final spots = <FlSpot>[
      for (int i = 0; i < validRecords.length; i++)
        FlSpot(
          validRecords[i].dateTime.millisecondsSinceEpoch.toDouble(),
          validValues[i],
        ),
    ];

    double minY = rawMin;
    double maxY = rawMax;
    final ySpan = (maxY - minY) < 1.0 ? 2.0 : (maxY - minY);
    minY -= ySpan * 0.12;
    maxY += ySpan * 0.28;

    final yRange = maxY - minY;
    final yInterval = _pickCleanYInterval(yRange);
    final latestVal = validValues.last;

    return SettingsGroupCard(
      padding: const EdgeInsets.all(18),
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
                  style: const TextStyle(
                    fontSize: 15.5,
                    fontWeight: FontWeight.w600,
                    color: WatchTheme.textPrimary,
                  ),
                ),
              ),
              const SizedBox(width: 8),
              Text(
                '${latestVal.toStringAsFixed(decimals)} $unit',
                style: WatchTheme.monoValue(
                  fontSize: 17.5,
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
                '${spots.length} samples',
                style: WatchTheme.monoMicro(
                  fontSize: 13,
                  color: WatchTheme.textMuted,
                ),
              ),
              Text(
                'Min ${rawMin.toStringAsFixed(decimals)} $unit  •  Max ${rawMax.toStringAsFixed(decimals)} $unit',
                style: WatchTheme.monoMicro(
                  fontSize: 13,
                  color: WatchTheme.textMuted,
                ),
              ),
            ],
          ),
          const SizedBox(height: 14),
          SizedBox(
            height: 165,
            child: LineChart(
              duration: Duration.zero,
              LineChartData(
                clipData: const FlClipData.horizontal(),
                minX: minX,
                maxX: maxX,
                minY: minY,
                maxY: maxY,
                lineTouchData: LineTouchData(
                  getTouchLineEnd: (barData, spotIndex) =>
                      barData.spots[spotIndex].y,
                  getTouchLineStart: (barData, spotIndex) =>
                      barData.spots[spotIndex].y + (26.0 / 139.0) * yRange,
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
                      final dt = DateTime.fromMillisecondsSinceEpoch(
                        s.x.round(),
                      );
                      final timeStr = DateFormat('HH:mm').format(dt);
                      return LineTooltipItem(
                        '${s.y.toStringAsFixed(decimals)} $unit\n',
                        const TextStyle(
                          color: WatchTheme.plotBlue,
                          fontWeight: FontWeight.w700,
                          fontSize: 13.5,
                        ),
                        children: [
                          TextSpan(
                            text: timeStr,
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
                      reservedSize: 50,
                      interval: yInterval,
                      minIncluded: false,
                      maxIncluded: false,
                      getTitlesWidget: (val, meta) {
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
                      minIncluded: false,
                      maxIncluded: false,
                      getTitlesWidget: (val, meta) {
                        final dt = DateTime.fromMillisecondsSinceEpoch(
                          val.round(),
                        );
                        final fmt = (xInterval >= 86400000.0)
                            ? DateFormat('MM/dd')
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

  /// Selects a clock-aligned X-axis tick interval (1m, 2m, 5m, 10m, 15m, 30m, 60m, 2h, 4h, 6h, 12h, 24h)
  /// so bottom labels always land on clean `:00`, `:10`, `:15`, `:30` boundaries.
  double _pickCleanTimeIntervalMs(double spanMs) {
    final spanMin = spanMs / 60000.0;
    const stepsMin = <int>[
      1,
      2,
      5,
      10,
      15,
      30,
      60,
      120,
      240,
      360,
      720,
      1440,
    ];
    for (final step in stepsMin) {
      if ((spanMin / step) <= 6.1) {
        return step * 60000.0;
      }
    }
    return 1440 * 60000.0;
  }

  double _pickCleanYInterval(double yRange) {
    const steps = <double>[
      0.1,
      0.2,
      0.25,
      0.5,
      1.0,
      2.0,
      5.0,
      10.0,
      20.0,
      25.0,
      50.0,
      100.0,
      200.0,
      500.0,
      1000.0,
    ];
    for (final s in steps) {
      if ((yRange / s) <= 5.0) {
        return s;
      }
    }
    return (yRange / 4.0).clamp(1.0, 10000.0);
  }

  String _formatLogTypeLabel(String type) {
    switch (type) {
      case 'sensor':
        return 'Sensor';
      case 'boot':
        return 'Boot';
      case 'time_anchor':
        return 'Time Anchor';
      default:
        return type;
    }
  }

  Color _logTypeColor(String type) {
    switch (type) {
      case 'sensor':
        return WatchTheme.plotBlue;
      case 'boot':
        return WatchTheme.statusGreen;
      case 'time_anchor':
        return WatchTheme.accentAmber;
      default:
        return WatchTheme.textMuted;
    }
  }

  IconData _logTypeIcon(String type) {
    switch (type) {
      case 'sensor':
        return Icons.sensors_outlined;
      case 'boot':
        return Icons.power_settings_new;
      case 'time_anchor':
        return Icons.schedule_outlined;
      default:
        return Icons.data_object;
    }
  }

  String _formatUptime(int totalSeconds) {
    final s = totalSeconds.clamp(0, 99999999);
    if (s < 60) return '${s}s';
    if (s < 3600) return '${s ~/ 60}m ${s % 60}s';
    final h = s ~/ 3600;
    final m = (s % 3600) ~/ 60;
    final remS = s % 60;
    if (h < 24) return '${h}h ${m}m ${remS}s';
    final d = h ~/ 24;
    return '${d}d ${h % 24}h ${m}m';
  }

  String _formatShortTimestamp(DateTime dt, DateTime now) {
    final sameDay =
        dt.year == now.year && dt.month == now.month && dt.day == now.day;
    return sameDay
        ? DateFormat('HH:mm:ss').format(dt)
        : DateFormat('dd MMM HH:mm').format(dt);
  }

  String _formatLogTileSummary(HasioLogRecord r) {
    if (r.type == 'sensor') {
      final parts = <String>[];
      if (r.socPct != null) parts.add('${r.socPct}%');
      if (r.tempC != null) parts.add('${r.tempC!.toStringAsFixed(1)}°C');
      if (r.rhPct != null) parts.add('${r.rhPct!.toStringAsFixed(0)}% RH');
      if (r.stepsDelta != null && r.stepsDelta! > 0) {
        parts.add('+${r.stepsDelta} st');
      }
      return parts.join(' · ');
    }
    if (r.type == 'boot') {
      return 'Boot #${r.bootId}';
    }
    if (r.type == 'time_anchor') {
      return 'Clock synced · Boot #${r.bootId}';
    }
    return 'Boot #${r.bootId}';
  }

  String _prettyJson(String raw) {
    try {
      final decoded = jsonDecode(raw);
      return const JsonEncoder.withIndent('  ').convert(decoded);
    } catch (_) {
      return raw;
    }
  }

  Widget _buildDetailRow(String label, String value, {String? subValue}) {
    return Padding(
      padding: const EdgeInsets.symmetric(vertical: 5),
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          SizedBox(
            width: 118,
            child: Text(
              label,
              style: const TextStyle(
                fontSize: 13,
                color: WatchTheme.textMuted,
              ),
            ),
          ),
          const SizedBox(width: 8),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.end,
              children: [
                Text(
                  value,
                  textAlign: TextAlign.right,
                  style: WatchTheme.monoValue(
                    fontSize: 14,
                    fontWeight: FontWeight.w600,
                    color: WatchTheme.textPrimary,
                  ),
                ),
                if (subValue != null) ...[
                  const SizedBox(height: 1),
                  Text(
                    subValue,
                    textAlign: TextAlign.right,
                    style: const TextStyle(
                      fontSize: 12,
                      color: WatchTheme.textMuted,
                    ),
                  ),
                ],
              ],
            ),
          ),
        ],
      ),
    );
  }

  Future<void> _showLogDetailDialog(
    BuildContext context,
    HasioLogRecord r,
  ) async {
    final hasValidEpoch = r.unixSec > 1700000000;

    final String receivedStr;
    String? rxDelayNote;
    if (r.receivedAt != null) {
      receivedStr = DateFormat('yyyy-MM-dd HH:mm:ss').format(r.receivedAt!);
      if (hasValidEpoch) {
        final deltaSec = r.receivedAt!.difference(r.dateTime).inSeconds;
        if (deltaSec >= 0) {
          rxDelayNote = '+${_formatUptime(deltaSec)} after watch';
        }
      }
    } else {
      receivedStr = 'Not recorded';
      rxDelayNote = 'Cached before tracking';
    }

    final typeColor = _logTypeColor(r.type);
    final pretty = _prettyJson(r.rawJson);

    await showDialog<void>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: Row(
          children: [
            CircleAvatar(
              radius: 16,
              backgroundColor: typeColor.withValues(alpha: 0.12),
              foregroundColor: typeColor,
              child: Icon(_logTypeIcon(r.type), size: 18),
            ),
            const SizedBox(width: 10),
            Expanded(
              child: Text(
                '${_formatLogTypeLabel(r.type)} #${r.seq}',
                style: const TextStyle(
                  fontSize: 18,
                  fontWeight: FontWeight.w600,
                ),
              ),
            ),
          ],
        ),
        content: SizedBox(
          width: double.maxFinite,
          child: SingleChildScrollView(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              mainAxisSize: MainAxisSize.min,
              children: [
                _buildDetailRow('First Received', receivedStr, subValue: rxDelayNote),
                const SizedBox(height: 12),
                const Text(
                  'Raw JSON',
                  style: TextStyle(
                    fontSize: 12.5,
                    fontWeight: FontWeight.w600,
                    color: WatchTheme.textMuted,
                  ),
                ),
                const SizedBox(height: 6),
                Container(
                  width: double.infinity,
                  padding: const EdgeInsets.all(10),
                  decoration: BoxDecoration(
                    color: WatchTheme.surfaceSubtle,
                    borderRadius: BorderRadius.circular(10),
                  ),
                  child: SelectableText(
                    pretty,
                    style: WatchTheme.monoMicro(
                      fontSize: 12.5,
                      color: WatchTheme.textPrimary,
                      monospace: true,
                    ),
                  ),
                ),
              ],
            ),
          ),
        ),
        actions: [
          TextButton.icon(
            onPressed: () {
              Clipboard.setData(ClipboardData(text: r.rawJson));
              Navigator.of(ctx).pop();
              ScaffoldMessenger.of(context).showSnackBar(
                SnackBar(
                  content: Text('Copied log #${r.seq} JSON'),
                  duration: const Duration(seconds: 2),
                ),
              );
            },
            icon: const Icon(Icons.copy_outlined, size: 18),
            label: const Text('Copy JSON'),
          ),
          FilledButton.tonal(
            onPressed: () => Navigator.of(ctx).pop(),
            child: const Text('Close'),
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
          'No cached JSONL records',
          style: WatchTheme.label(fontSize: 15),
        ),
      );
    }

    final now = DateTime.now();

    return Scrollbar(
      controller: _jsonlScrollCtrl,
      thumbVisibility: true,
      interactive: true,
      thickness: 6,
      radius: const Radius.circular(3),
      child: ListView.separated(
        controller: _jsonlScrollCtrl,
        padding: const EdgeInsets.fromLTRB(16, 4, 16, 24),
        itemCount: reversed.length,
        separatorBuilder: (_, __) => const SizedBox(height: 6),
        itemBuilder: (context, idx) {
          final r = reversed[idx];
          final typeColor = _logTypeColor(r.type);
          final shortTs = r.unixSec > 1700000000
              ? _formatShortTimestamp(r.dateTime, now)
              : _formatUptime(r.uptimeSec);
          final summary = _formatLogTileSummary(r);

          return SettingsGroupCard(
            child: InkWell(
              onTap: () => _showLogDetailDialog(context, r),
              child: Padding(
                padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 11),
                child: Row(
                  children: [
                    CircleAvatar(
                      radius: 16,
                      backgroundColor: typeColor.withValues(alpha: 0.12),
                      foregroundColor: typeColor,
                      child: Icon(_logTypeIcon(r.type), size: 17),
                    ),
                    const SizedBox(width: 12),
                    Expanded(
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          Row(
                            children: [
                              Text(
                                '#${r.seq}',
                                style: WatchTheme.monoValue(
                                  fontSize: 14.5,
                                  color: WatchTheme.textPrimary,
                                ),
                              ),
                              const SizedBox(width: 8),
                              Text(
                                _formatLogTypeLabel(r.type),
                                style: TextStyle(
                                  fontSize: 13.5,
                                  fontWeight: FontWeight.w500,
                                  color: typeColor,
                                ),
                              ),
                            ],
                          ),
                          if (summary.isNotEmpty) ...[
                            const SizedBox(height: 2),
                            Text(
                              summary,
                              maxLines: 1,
                              overflow: TextOverflow.ellipsis,
                              style: WatchTheme.monoMicro(
                                fontSize: 13,
                                color: WatchTheme.textMuted,
                              ),
                            ),
                          ],
                        ],
                      ),
                    ),
                    const SizedBox(width: 8),
                    Text(
                      shortTs,
                      style: WatchTheme.monoMicro(
                        fontSize: 13.5,
                        color: WatchTheme.textMuted,
                      ),
                    ),
                    const SizedBox(width: 2),
                    const Icon(
                      Icons.chevron_right,
                      size: 18,
                      color: WatchTheme.textDim,
                    ),
                  ],
                ),
              ),
            ),
          );
        },
      ),
    );
  }
}
