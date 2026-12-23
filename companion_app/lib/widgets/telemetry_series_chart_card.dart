import 'dart:math' as math;
import 'package:fl_chart/fl_chart.dart';
import 'package:flutter/material.dart';
import '../theme/app_theme.dart';
import 'interactive_time_series_chart.dart';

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
    172800,
    259200,
    604800,
    1209600,
    2592000,
  ];
  final minStepSec = allowSubMinute ? 5 : 60;
  final spanSec = spanMs / 1000.0;
  for (final step in stepsSec) {
    if (step < minStepSec) continue;
    if ((spanSec / step) <= maxTicks) {
      return step * 1000.0;
    }
  }
  return stepsSec.last * 1000.0;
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
  final Object? resetKey;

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
    this.resetKey,
  });

  static const double _leftReservedSize = 50.0;
  static const double _chartHeight = 165.0;
  static const double _plotHeight = _chartHeight - 26.0;

  @override
  Widget build(BuildContext context) {
    if (items.isEmpty) {
      return const SizedBox.shrink();
    }

    double fullRawMin = double.infinity;
    double fullRawMax = double.negativeInfinity;
    final spots = <FlSpot>[];

    for (int i = 0; i < items.length; i++) {
      final dt = timeSelector(items[i]);
      final v = valueSelector(items[i]);
      if (v < fullRawMin) fullRawMin = v;
      if (v > fullRawMax) fullRawMax = v;
      spots.add(FlSpot(dt.millisecondsSinceEpoch.toDouble(), v));
    }

    final firstMs = spots.first.x;
    final lastMs = spots.last.x;
    final dataMinX = firstMs;
    final dataMaxX = (lastMs > firstMs) ? lastMs : (firstMs + 60000.0);
    final latestVal = spots.last.y;
    final displaySampleCount = sampleCount ?? spots.length;

    String fmtVal(double v) => unit.isEmpty
        ? v.toStringAsFixed(decimals)
        : '${v.toStringAsFixed(decimals)} $unit';

    ({double minY, double maxY, double yInterval}) computeYAxis(
      double rawMin,
      double rawMax,
    ) {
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
      return (minY: minY, maxY: maxY, yInterval: yInterval);
    }

    return InteractiveTimeSeriesViewport(
      dataMinX: dataMinX,
      dataMaxX: dataMaxX,
      scrubSpots: spots,
      leftReservedSize: _leftReservedSize,
      chartHeight: _chartHeight,
      zoomEnabled: spots.length >= 2 && lastMs > firstMs,
      resetKey: resetKey,
      accentColor: WatchTheme.plotBlue,
      chartDataBuilder: (context, viewport, activeSpotIndex) {
        final spanMs = viewport.viewSpan;
        final xInterval = pickCleanTimeIntervalMs(
          spanMs,
          allowSubMinute: true,
          maxTicks: spanMs < 5 * 60 * 1000.0 ? 4.5 : 5.2,
        );

        final visBounds = viewport.isZoomed
            ? computeVisibleYBounds(
                spots,
                viewMinX: viewport.viewMinX,
                viewMaxX: viewport.viewMaxX,
              )
            : null;
        final yAxis = computeYAxis(
          visBounds?.minY ?? fullRawMin,
          visBounds?.maxY ?? fullRawMax,
        );
        final yRange = yAxis.maxY - yAxis.minY;

        final primaryBar = LineChartBarData(
          spots: spots,
          showingIndicators:
              activeSpotIndex != null ? [activeSpotIndex] : const [],
          isCurved: false,
          color: WatchTheme.plotBlue,
          barWidth: 2.2,
          dotData: const FlDotData(show: false),
          belowBarData: BarAreaData(show: false),
        );

        return LineChartData(
          clipData: const FlClipData.horizontal(),
          minX: viewport.viewMinX,
          maxX: viewport.viewMaxX,
          minY: yAxis.minY,
          maxY: yAxis.maxY,
          showingTooltipIndicators: activeSpotIndex != null
              ? [
                  ShowingTooltipIndicators([
                    LineBarSpot(primaryBar, 0, spots[activeSpotIndex]),
                  ]),
                ]
              : const [],
          lineTouchData: LineTouchData(
            enabled: true,
            handleBuiltInTouches: false,
            getTouchLineEnd: (barData, spotIndex) => barData.spots[spotIndex].y,
            getTouchLineStart: (barData, spotIndex) =>
                barData.spots[spotIndex].y + (26.0 / _plotHeight) * yRange,
            getTouchedSpotIndicator: (barData, spotIndexes) => spotIndexes
                .map(
                  (_) => TouchedSpotIndicatorData(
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
                final dt = DateTime.fromMillisecondsSinceEpoch(s.x.round());
                final dateTimeStr =
                    formatChartTooltipDateTime(dt, includeSeconds: true);
                return LineTooltipItem(
                  '${fmtVal(s.y)}\n',
                  const TextStyle(
                    color: WatchTheme.plotBlue,
                    fontWeight: FontWeight.w700,
                    fontSize: 13.5,
                    fontFeatures: WatchTheme.tabular,
                  ),
                  children: [
                    TextSpan(
                      text: dateTimeStr,
                      style: const TextStyle(
                        color: WatchTheme.textMuted,
                        fontWeight: FontWeight.w500,
                        fontSize: 11.5,
                        fontFeatures: WatchTheme.tabular,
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
            horizontalInterval: yAxis.yInterval,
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
                reservedSize: _leftReservedSize,
                interval: yAxis.yInterval,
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
                  final dt = DateTime.fromMillisecondsSinceEpoch(val.round());
                  return SideTitleWidget(
                    axisSide: meta.axisSide,
                    space: 6,
                    child: Text(
                      formatChartXAxisTick(dt, xIntervalMs: xInterval),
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
          lineBarsData: [primaryBar],
        );
      },
      layoutBuilder: (context, viewport, activeSpotIndex, resetZoom, chart) {
        final visBounds = viewport.isZoomed
            ? computeVisibleYBounds(
                spots,
                viewMinX: viewport.viewMinX,
                viewMaxX: viewport.viewMaxX,
              )
            : null;
        final metaCount = viewport.isZoomed
            ? '${visBounds?.visibleCount ?? 0} in view'
            : '$displaySampleCount samples';
        final metaMinMax = (viewport.isZoomed &&
                visBounds != null &&
                visBounds.sampleMinY != null &&
                visBounds.sampleMaxY != null)
            ? 'Min ${fmtVal(visBounds.sampleMinY!)}  •  Max ${fmtVal(visBounds.sampleMaxY!)}'
            : 'Min ${fmtVal(fullRawMin)}  •  Max ${fmtVal(fullRawMax)}';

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
                    metaCount,
                    style: WatchTheme.monoMicro(
                      fontSize: 13,
                      color: WatchTheme.textMuted,
                    ),
                  ),
                  Text(
                    metaMinMax,
                    style: WatchTheme.monoMicro(
                      fontSize: 13,
                      color: WatchTheme.textMuted,
                    ),
                  ),
                ],
              ),
              const SizedBox(height: 14),
              chart,
            ],
          ),
        );
      },
    );
  }
}
