import 'dart:math' as math;
import 'package:fl_chart/fl_chart.dart';
import 'package:flutter/material.dart';
import 'package:intl/intl.dart';
import '../theme/app_theme.dart';

/// Picks a human-friendly X-axis time grid interval (in ms) for [spanMs].
double pickCleanTimeIntervalMs(
  double spanMs, {
  bool allowSubMinute = false,
  double maxTicks = 6.1,
}) {
  const stepsSec = <int>[
    5,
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
    86400,
  ];
  final minStepSec = allowSubMinute ? 5 : 60;
  final spanSec = spanMs / 1000.0;
  for (final step in stepsSec) {
    if (step < minStepSec) continue;
    if ((spanSec / step) <= maxTicks) {
      return step * 1000.0;
    }
  }
  return 86400 * 1000.0;
}

/// Picks a human-friendly Y-axis grid interval for [yRange].
double pickCleanYInterval(double yRange, {double minStep = 0.1}) {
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
    2000.0,
    2500.0,
    5000.0,
    10000.0,
    20000.0,
    25000.0,
  ];
  for (final s in steps) {
    if (s < minStep) continue;
    if ((yRange / s) <= 5.0) {
      return s;
    }
  }
  return (yRange / 4.0).clamp(minStep, 50000.0);
}

class TelemetrySeriesChartCard<T> extends StatelessWidget {
  final String title;
  final List<T> items;
  final DateTime Function(T) timeSelector;
  final double Function(T) valueSelector;
  final String unit;
  final int decimals;
  final int? sampleCount;
  final bool clampMinZero;

  const TelemetrySeriesChartCard({
    super.key,
    required this.title,
    required this.items,
    required this.timeSelector,
    required this.valueSelector,
    required this.unit,
    required this.decimals,
    this.sampleCount,
    this.clampMinZero = false,
  });

  @override
  Widget build(BuildContext context) {
    if (items.isEmpty) {
      return const SizedBox.shrink();
    }

    double rawMin = double.infinity;
    double rawMax = double.negativeInfinity;
    final spots = <FlSpot>[];

    for (int i = 0; i < items.length; i++) {
      final dt = timeSelector(items[i]);
      final v = valueSelector(items[i]);
      if (v < rawMin) rawMin = v;
      if (v > rawMax) rawMax = v;
      spots.add(FlSpot(dt.millisecondsSinceEpoch.toDouble(), v));
    }

    final firstMs = spots.first.x;
    final lastMs = spots.last.x;
    final minX = firstMs;
    final maxX = (lastMs > firstMs) ? lastMs : (firstMs + 60000.0);
    final xInterval = pickCleanTimeIntervalMs(maxX - minX);

    double minY = rawMin;
    double maxY = rawMax;
    final ySpan = (maxY - minY) < 1.0 ? 2.0 : (maxY - minY);
    minY -= ySpan * 0.12;
    maxY += ySpan * 0.28;
    if (clampMinZero) {
      minY = math.max(0.0, minY);
      if (decimals == 0 && (maxY - minY) < 4.0) {
        maxY = minY + 4.0;
      }
    }

    final yRange = maxY - minY;
    final yInterval = pickCleanYInterval(
      yRange,
      minStep: decimals == 0 ? 1.0 : 0.1,
    );
    final latestVal = spots.last.y;
    final displaySampleCount = sampleCount ?? spots.length;
    String fmtVal(double v) => unit.isEmpty
        ? v.toStringAsFixed(decimals)
        : '${v.toStringAsFixed(decimals)} $unit';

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
                fmtVal(latestVal),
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
                '$displaySampleCount samples',
                style: WatchTheme.monoMicro(
                  fontSize: 13,
                  color: WatchTheme.textMuted,
                ),
              ),
              Text(
                'Min ${fmtVal(rawMin)}  •  Max ${fmtVal(rawMax)}',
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
                        '${fmtVal(s.y)}\n',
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
}
