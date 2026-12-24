import 'dart:math' as math;
import 'package:fl_chart/fl_chart.dart';
import 'package:flutter/material.dart';
import '../models/hasio_models.dart';
import '../theme/app_theme.dart';
import 'interactive_time_series_chart.dart';
import 'telemetry_series_chart_card.dart';

/// Formats a signed clock offset (seconds) with optional ±uncertainty (ms).
String formatClockOffsetVal(double errSec, {double? uncertaintyMs}) {
  final absMs = errSec.abs() * 1000.0;
  final sign = errSec > 0.00005 ? '+' : (errSec < -0.00005 ? '-' : '');
  if (absMs < 1000.0) {
    final uncSuffix =
        uncertaintyMs != null ? ' ±${uncertaintyMs.toStringAsFixed(1)}' : '';
    return '$sign${absMs.toStringAsFixed(1)}$uncSuffix ms';
  }
  final uncSecSuffix =
      uncertaintyMs != null ? ' ±${uncertaintyMs.toStringAsFixed(1)} ms' : '';
  if (errSec.abs() < 10.0) {
    return '$sign${errSec.abs().toStringAsFixed(2)} s$uncSecSuffix';
  }
  return '$sign${errSec.abs().toStringAsFixed(1)} s$uncSecSuffix';
}

/// Signed logarithmic transform (piecewise linear inside ±1 ms, exact log10
/// decades outside):
/// `0 -> 0 ms, ±1 -> ±1 ms, ±2 -> ±10 ms, ±3 -> ±100 ms, ±4 -> ±1 s, ±5 -> ±10 s`
double clockErrSecToLogY(double errSec) {
  final ms = errSec * 1000.0;
  if (ms.abs() <= 1.0) {
    return ms;
  }
  final log10Val = math.log(ms.abs()) / math.ln10;
  return ms.sign * (1.0 + log10Val);
}

/// Formats a decade tick label for [clockErrSecToLogY].
String formatClockErrLogYTick(double logY) {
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

/// Interactive signed-log Clock Offset chart matching telemetry chart controls:
/// pinch-to-zoom, double-tap zoom/reset, horizontal pan when zoomed, and
/// long-press + drag inspection popup with date & time.
class ClockErrorChart extends StatelessWidget {
  final List<HasioClockErrorPoint> points;

  const ClockErrorChart({
    super.key,
    required this.points,
  });

  static const double _leftReservedSize = 52.0;
  static const double _chartHeight = 164.0;
  static const double _plotHeight = _chartHeight - 26.0;

  @override
  Widget build(BuildContext context) {
    if (points.length < 2) {
      return const SizedBox.shrink();
    }

    final spots = <FlSpot>[
      for (final p in points)
        FlSpot(
          p.timestamp.millisecondsSinceEpoch.toDouble(),
          clockErrSecToLogY(p.errorSec),
        ),
    ];

    final firstMs = spots.first.x;
    final lastMs = spots.last.x;
    final dataMinX = firstMs;
    final dataMaxX = (lastMs > firstMs) ? lastMs : (firstMs + 60000.0);

    double fullMaxAbsLogY = 2.0;
    for (final s in spots) {
      final absY = s.y.abs();
      if (absY > fullMaxAbsLogY) fullMaxAbsLogY = absY;
    }

    return Padding(
      padding: const EdgeInsets.only(right: 4, top: 4, bottom: 4),
      child: InteractiveTimeSeriesViewport(
        dataMinX: dataMinX,
        dataMaxX: dataMaxX,
        scrubSpots: spots,
        leftReservedSize: _leftReservedSize,
        chartHeight: _chartHeight,
        zoomEnabled: lastMs > firstMs,
        accentColor: WatchTheme.plotBlue,
        chartDataBuilder: (context, viewport, activeSpotIndex) {
          final spanMs = viewport.viewSpan;
          final xInterval = pickCleanTimeIntervalMs(
            spanMs,
            allowSubMinute: true,
            maxTicks: spanMs < 5 * 60 * 1000.0 ? 4.2 : 4.8,
          );

          final visBounds = viewport.isZoomed
              ? computeVisibleYBounds(
                  spots,
                  viewMinX: viewport.viewMinX,
                  viewMaxX: viewport.viewMaxX,
                )
              : null;

          final double maxAbsLogY;
          if (visBounds != null) {
            maxAbsLogY = math.max(
              2.0,
              math.max(visBounds.minY.abs(), visBounds.maxY.abs()),
            );
          } else {
            maxAbsLogY = fullMaxAbsLogY;
          }

          final topDecade = maxAbsLogY.ceil().clamp(2, 6).toDouble();
          final minY = -topDecade - 0.25;
          final maxY = topDecade + 0.25;
          final yRange = maxY - minY;
          const double yInterval = 1.0;

          final visibleCount = visBounds?.visibleCount ?? points.length;
          final visibleSyncXs = <double>[
            for (final p in points)
              if (p.committed == true)
                if (p.timestamp.millisecondsSinceEpoch >= viewport.viewMinX &&
                    p.timestamp.millisecondsSinceEpoch <= viewport.viewMaxX)
                  p.timestamp.millisecondsSinceEpoch.toDouble(),
          ];

          final primaryBar = LineChartBarData(
            spots: spots,
            showingIndicators:
                activeSpotIndex != null ? [activeSpotIndex] : const [],
            isCurved: false,
            color: WatchTheme.plotBlue,
            barWidth: 2.2,
            dotData: FlDotData(show: visibleCount <= 24),
            belowBarData: BarAreaData(show: false),
          );

          return LineChartData(
            clipData: const FlClipData.horizontal(),
            minX: viewport.viewMinX,
            maxX: viewport.viewMaxX,
            minY: minY,
            maxY: maxY,
            showingTooltipIndicators: activeSpotIndex != null
                ? [
                    ShowingTooltipIndicators([
                      LineBarSpot(primaryBar, 0, spots[activeSpotIndex]),
                    ]),
                  ]
                : const [],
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
                for (final sx in visibleSyncXs)
                  VerticalLine(
                    x: sx,
                    color: WatchTheme.accentAmber.withValues(alpha: 0.8),
                    strokeWidth: 1.4,
                    dashArray: [3, 3],
                  ),
              ],
            ),
            lineTouchData: LineTouchData(
              enabled: true,
              handleBuiltInTouches: false,
              getTouchLineEnd: (barData, spotIndex) =>
                  barData.spots[spotIndex].y,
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
                  final idx = s.spotIndex.clamp(0, points.length - 1);
                  final pt = points[idx];
                  final dt = DateTime.fromMillisecondsSinceEpoch(s.x.round());
                  final dateTimeStr =
                      formatChartTooltipDateTime(dt, includeSeconds: true);
                  final metaParts = <String>[
                    if (pt.rttMs != null)
                      'RTT ${pt.rttMs!.toStringAsFixed(1)}ms',
                    if (pt.committed == true) 'SYNC',
                  ];
                  final metaLine = metaParts.join(' · ');

                  return LineTooltipItem(
                    '${formatClockOffsetVal(pt.errorSec, uncertaintyMs: pt.uncertaintyMs)}\n',
                    const TextStyle(
                      color: WatchTheme.plotBlue,
                      fontWeight: FontWeight.w700,
                      fontSize: 13.5,
                      fontFeatures: WatchTheme.tabular,
                    ),
                    children: [
                      TextSpan(
                        text:
                            metaLine.isEmpty ? dateTimeStr : '$dateTimeStr\n',
                        style: const TextStyle(
                          color: WatchTheme.textMuted,
                          fontWeight: FontWeight.w500,
                          fontSize: 11.5,
                          fontFeatures: WatchTheme.tabular,
                        ),
                      ),
                      if (metaLine.isNotEmpty)
                        TextSpan(
                          text: metaLine,
                          style: const TextStyle(
                            color: WatchTheme.textDim,
                            fontWeight: FontWeight.w500,
                            fontSize: 11,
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
                  reservedSize: _leftReservedSize,
                  interval: yInterval,
                  minIncluded: false,
                  maxIncluded: false,
                  getTitlesWidget: (val, meta) {
                    final label = formatClockErrLogYTick(val);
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
          return chart;
        },
      ),
    );
  }
}
