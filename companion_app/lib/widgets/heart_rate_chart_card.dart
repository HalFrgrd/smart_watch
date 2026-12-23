import 'dart:math' as math;
import 'package:fl_chart/fl_chart.dart';
import 'package:flutter/material.dart';
import 'package:intl/intl.dart';
import '../services/hssf_store.dart';
import '../theme/app_theme.dart';
import 'interactive_time_series_chart.dart';
import 'telemetry_series_chart_card.dart';

/// Minimum valid wall-clock UTC epoch (ms) for HSSF samples (~Nov 2023).
const int kMinValidHssfUtcMs = 1700000000000;

/// Unique identifier for a sports workout session on the watch.
///
/// Workouts always start and finish within a single watch boot (shutdown
/// finalizes active sessions), so `(bootId, sessionId)` uniquely identifies a
/// session even if NVS settings are reset across reflashes.
typedef SportsSessionKey = ({int bootId, int sessionId});

class HrWorkoutSession {
  final int bootId;
  final int sessionId;
  final DateTime startTime;
  final DateTime endTime;
  final Duration activeDuration;
  final List<HssfSportsHrSample> samples;
  final List<HssfSportsEventSample> events;
  final double avgBpm;
  final int minBpm;
  final int maxBpm;
  final bool isClosed;

  const HrWorkoutSession({
    required this.bootId,
    required this.sessionId,
    required this.startTime,
    required this.endTime,
    required this.activeDuration,
    required this.samples,
    required this.events,
    required this.avgBpm,
    required this.minBpm,
    required this.maxBpm,
    required this.isClosed,
  });

  SportsSessionKey get key => (bootId: bootId, sessionId: sessionId);
}

class HeartRateChartSeries {
  final List<FlSpot> minSpots;
  final List<FlSpot> maxSpots;
  final List<FlSpot> avgSpots;
  final List<HssfSportsHrSample?> spotSamples;
  final Set<double> isolatedSpotXs;
  final double avgBpm;
  final int minBpm;
  final int maxBpm;
  final int validCount;
  final bool hasRangeBand;

  const HeartRateChartSeries({
    required this.minSpots,
    required this.maxSpots,
    required this.avgSpots,
    required this.spotSamples,
    required this.isolatedSpotXs,
    required this.avgBpm,
    required this.minBpm,
    required this.maxBpm,
    required this.validCount,
    required this.hasRangeBand,
  });
}

/// Groups valid, non-discarded [HssfSportsHrSample]s into chronological
/// [HrWorkoutSession] summaries using [allEvents] for discard filtering,
/// pause-aware active duration, and session boundaries.
List<HrWorkoutSession> buildHrWorkoutSessions(
  List<HssfSportsHrSample> allHrSamples,
  List<HssfSportsEventSample> allEvents,
) {
  final discardedKeys = <SportsSessionKey>{};
  final eventsByKey = <SportsSessionKey, List<HssfSportsEventSample>>{};

  for (final ev in allEvents) {
    final key = (bootId: ev.bootId, sessionId: ev.sessionId);
    if (ev.event == 'DISCARD') {
      discardedKeys.add(key);
    }
    if (ev.utcMs != null && ev.utcMs! >= kMinValidHssfUtcMs) {
      eventsByKey.putIfAbsent(key, () => []).add(ev);
    }
  }

  final samplesByKey = <SportsSessionKey, List<HssfSportsHrSample>>{};
  for (final s in allHrSamples) {
    if (s.utcMs == null || s.utcMs! < kMinValidHssfUtcMs) continue;
    if (s.avgBpm <= 0) continue;
    final key = (bootId: s.bootId, sessionId: s.sessionId);
    if (discardedKeys.contains(key)) continue;
    samplesByKey.putIfAbsent(key, () => []).add(s);
  }

  final sessions = <HrWorkoutSession>[];
  for (final entry in samplesByKey.entries) {
    final key = entry.key;
    final samples = List<HssfSportsHrSample>.of(entry.value)
      ..sort((a, b) => a.utcMs!.compareTo(b.utcMs!));
    if (samples.isEmpty) continue;

    final events = List<HssfSportsEventSample>.of(
      eventsByKey[key] ?? const [],
    )..sort((a, b) => a.utcMs!.compareTo(b.utcMs!));

    var startTime = samples.first.dateTime;
    var endTime = samples.last.dateTime;
    var isClosed = false;

    for (final ev in events) {
      if (ev.event == 'START' && ev.dateTime.isBefore(startTime)) {
        startTime = ev.dateTime;
      } else if (ev.event == 'END') {
        isClosed = true;
        if (ev.dateTime.isAfter(endTime)) {
          endTime = ev.dateTime;
        }
      }
    }

    final activeDuration = _computeActiveDuration(
      samples: samples,
      events: events,
      startTime: startTime,
      endTime: endTime,
    );

    int weightedSum = 0;
    int totalWeight = 0;
    int minBpm = 999;
    int maxBpm = 0;
    for (final s in samples) {
      final w = s.samples > 0 ? s.samples : 1;
      weightedSum += s.avgBpm * w;
      totalWeight += w;
      final lo = s.minBpm > 0 ? math.min(s.minBpm, s.avgBpm) : s.avgBpm;
      final hi = s.maxBpm > 0 ? math.max(s.maxBpm, s.avgBpm) : s.avgBpm;
      if (lo < minBpm) minBpm = lo;
      if (hi > maxBpm) maxBpm = hi;
    }

    sessions.add(
      HrWorkoutSession(
        bootId: key.bootId,
        sessionId: key.sessionId,
        startTime: startTime,
        endTime: endTime,
        activeDuration: activeDuration,
        samples: List.unmodifiable(samples),
        events: List.unmodifiable(events),
        avgBpm: totalWeight > 0 ? weightedSum / totalWeight : 0.0,
        minBpm: minBpm == 999 ? samples.first.avgBpm : minBpm,
        maxBpm: maxBpm == 0 ? samples.first.avgBpm : maxBpm,
        isClosed: isClosed,
      ),
    );
  }

  sessions.sort((a, b) => a.startTime.compareTo(b.startTime));
  return sessions;
}

Duration _computeActiveDuration({
  required List<HssfSportsHrSample> samples,
  required List<HssfSportsEventSample> events,
  required DateTime startTime,
  required DateTime endTime,
}) {
  if (events.isNotEmpty) {
    Duration total = Duration.zero;
    DateTime? runningSince;
    if (events.first.event != 'START') {
      runningSince = samples.first.dateTime;
    }
    for (final ev in events) {
      switch (ev.event) {
        case 'START':
        case 'RESUME':
          runningSince ??= ev.dateTime;
        case 'PAUSE':
        case 'END':
          if (runningSince != null && ev.dateTime.isAfter(runningSince)) {
            total += ev.dateTime.difference(runningSince);
          }
          runningSince = null;
      }
    }
    if (runningSince != null && endTime.isAfter(runningSince)) {
      total += endTime.difference(runningSince);
    }
    if (total > Duration.zero) {
      return total;
    }
  }

  final span = endTime.difference(startTime);
  if (span > Duration.zero) {
    return span;
  }
  final totalSec = samples.fold<int>(
    0,
    (sum, s) => sum + (s.samples > 0 ? s.samples : 5),
  );
  return Duration(seconds: totalSec);
}

/// Builds aligned `min`, `max`, and `avg` `FlSpot` series with [FlSpot.nullSpot]
/// breaks across session boundaries, pause/resume events, and gaps exceeding
/// [gapBreakThreshold].
HeartRateChartSeries buildHeartRateChartSeries(
  List<HssfSportsHrSample> samples,
  List<HssfSportsEventSample> allEvents, {
  Duration gapBreakThreshold = const Duration(seconds: 20),
}) {
  final valid = samples
      .where(
        (s) =>
            s.utcMs != null &&
            s.utcMs! >= kMinValidHssfUtcMs &&
            s.avgBpm > 0,
      )
      .toList()
    ..sort((a, b) => a.utcMs!.compareTo(b.utcMs!));

  if (valid.isEmpty) {
    return const HeartRateChartSeries(
      minSpots: [],
      maxSpots: [],
      avgSpots: [],
      spotSamples: [],
      isolatedSpotXs: {},
      avgBpm: 0,
      minBpm: 0,
      maxBpm: 0,
      validCount: 0,
      hasRangeBand: false,
    );
  }

  final eventsByKey = <SportsSessionKey, List<HssfSportsEventSample>>{};
  for (final ev in allEvents) {
    if (ev.utcMs == null || ev.utcMs! < kMinValidHssfUtcMs) continue;
    if (ev.event == 'PAUSE' ||
        ev.event == 'RESUME' ||
        ev.event == 'START' ||
        ev.event == 'END') {
      final key = (bootId: ev.bootId, sessionId: ev.sessionId);
      eventsByKey.putIfAbsent(key, () => []).add(ev);
    }
  }
  for (final list in eventsByKey.values) {
    list.sort((a, b) => a.utcMs!.compareTo(b.utcMs!));
  }

  bool hasBoundaryEventBetween(
    HssfSportsHrSample prev,
    HssfSportsHrSample curr,
  ) {
    final key = (bootId: curr.bootId, sessionId: curr.sessionId);
    final evs = eventsByKey[key];
    if (evs == null || evs.isEmpty) return false;
    final prevMs = prev.utcMs!;
    final currMs = curr.utcMs!;
    for (final ev in evs) {
      final evMs = ev.utcMs!;
      if (evMs > currMs) break;
      if (ev.event == 'PAUSE' || ev.event == 'END') {
        // PAUSE/END can share the exact timestamp of the partial HR bucket
        // flushed right before it, so require strict `< currMs`.
        if (evMs >= prevMs && evMs < currMs) return true;
      } else if (ev.event == 'RESUME' || ev.event == 'START') {
        // RESUME/START occurs before the next bucket, so allow `<= currMs`.
        if (evMs > prevMs && evMs <= currMs) return true;
      }
    }
    return false;
  }

  final minSpots = <FlSpot>[];
  final maxSpots = <FlSpot>[];
  final avgSpots = <FlSpot>[];
  final spotSamples = <HssfSportsHrSample?>[];

  int weightedSum = 0;
  int totalWeight = 0;
  int minBpm = 999;
  int maxBpm = 0;
  bool hasRangeBand = false;

  final gapMs = gapBreakThreshold.inMilliseconds;

  for (int i = 0; i < valid.length; i++) {
    final curr = valid[i];
    if (i > 0) {
      final prev = valid[i - 1];
      final sameSession =
          curr.bootId == prev.bootId && curr.sessionId == prev.sessionId;
      final dtMs = curr.utcMs! - prev.utcMs!;
      final shouldBreak = !sameSession ||
          dtMs > gapMs ||
          hasBoundaryEventBetween(prev, curr);
      if (shouldBreak) {
        minSpots.add(FlSpot.nullSpot);
        maxSpots.add(FlSpot.nullSpot);
        avgSpots.add(FlSpot.nullSpot);
        spotSamples.add(null);
      }
    }

    final x = curr.dateTime.millisecondsSinceEpoch.toDouble();
    final avg = curr.avgBpm.toDouble();
    final loInt =
        curr.minBpm > 0 ? math.min(curr.minBpm, curr.avgBpm) : curr.avgBpm;
    final hiInt =
        curr.maxBpm > 0 ? math.max(curr.maxBpm, curr.avgBpm) : curr.avgBpm;

    if (hiInt > loInt) hasRangeBand = true;
    if (loInt < minBpm) minBpm = loInt;
    if (hiInt > maxBpm) maxBpm = hiInt;

    final w = curr.samples > 0 ? curr.samples : 1;
    weightedSum += curr.avgBpm * w;
    totalWeight += w;

    minSpots.add(FlSpot(x, loInt.toDouble()));
    maxSpots.add(FlSpot(x, hiInt.toDouble()));
    avgSpots.add(FlSpot(x, avg));
    spotSamples.add(curr);
  }

  final isolatedXs = <double>{};
  for (int i = 0; i < avgSpots.length; i++) {
    if (avgSpots[i].isNull()) continue;
    final prevNull = i == 0 || avgSpots[i - 1].isNull();
    final nextNull = i == avgSpots.length - 1 || avgSpots[i + 1].isNull();
    if (prevNull && nextNull) {
      isolatedXs.add(avgSpots[i].x);
    }
  }

  return HeartRateChartSeries(
    minSpots: minSpots,
    maxSpots: maxSpots,
    avgSpots: avgSpots,
    spotSamples: spotSamples,
    isolatedSpotXs: isolatedXs,
    avgBpm: totalWeight > 0 ? weightedSum / totalWeight : 0.0,
    minBpm: minBpm == 999 ? valid.first.avgBpm : minBpm,
    maxBpm: maxBpm == 0 ? valid.first.avgBpm : maxBpm,
    validCount: valid.length,
    hasRangeBand: hasRangeBand,
  );
}

String formatHrDuration(Duration d, {bool compact = false}) {
  final totalSec = d.inSeconds.clamp(0, 99999999);
  if (totalSec < 60) return '${totalSec}s';
  final totalMin = totalSec ~/ 60;
  final remSec = totalSec % 60;
  if (totalMin < 60) {
    if (compact || remSec == 0) return '${totalMin}m';
    return '${totalMin}m ${remSec}s';
  }
  final hrs = totalMin ~/ 60;
  final remMin = totalMin % 60;
  if (compact) {
    return remMin == 0 ? '${hrs}h' : '${hrs}h ${remMin}m';
  }
  return '${hrs}h ${remMin}m';
}

class HeartRateChartCard extends StatelessWidget {
  final List<HssfSportsHrSample> allHrSamples;
  final List<HssfSportsEventSample> allSportsEvents;
  final DateTime? cutoff;
  final String spanLabel;
  final SportsSessionKey? selectedSession;
  final ValueChanged<SportsSessionKey?> onSelectSession;
  final ValueChanged<HrWorkoutSession>? onViewLatestSession;

  const HeartRateChartCard({
    super.key,
    required this.allHrSamples,
    required this.allSportsEvents,
    required this.cutoff,
    required this.spanLabel,
    required this.selectedSession,
    required this.onSelectSession,
    this.onViewLatestSession,
  });

  static const Color _hrColor = WatchTheme.alertRed;

  @override
  Widget build(BuildContext context) {
    final allSessions = buildHrWorkoutSessions(allHrSamples, allSportsEvents);
    final now = DateTime.now();

    final windowSessions = cutoff == null
        ? allSessions
        : allSessions
            .where((s) => s.samples.any((pt) => pt.dateTime.isAfter(cutoff!)))
            .toList();

    if (windowSessions.isEmpty) {
      return _buildEmptyCard(context, allSessions, now);
    }

    HrWorkoutSession? activeSession;
    if (selectedSession != null) {
      for (final s in windowSessions) {
        if (s.key == selectedSession) {
          activeSession = s;
          break;
        }
      }
    }

    final List<HssfSportsHrSample> plotSamples;
    if (activeSession != null) {
      plotSamples = activeSession.samples;
    } else if (cutoff == null) {
      plotSamples = [
        for (final s in windowSessions) ...s.samples,
      ];
    } else {
      plotSamples = [
        for (final s in windowSessions)
          for (final pt in s.samples)
            if (pt.dateTime.isAfter(cutoff!)) pt,
      ];
    }

    final series = buildHeartRateChartSeries(plotSamples, allSportsEvents);
    if (series.validCount == 0) {
      return _buildEmptyCard(context, allSessions, now);
    }

    final firstMs = series.avgSpots.firstWhere((s) => s.isNotNull()).x;
    final lastMs = series.avgSpots.lastWhere((s) => s.isNotNull()).x;
    final double dataMinX;
    final double dataMaxX;
    if (lastMs > firstMs) {
      dataMinX = firstMs;
      dataMaxX = lastMs;
    } else {
      dataMinX = firstMs - 30000.0;
      dataMaxX = firstMs + 30000.0;
    }

    final bool multiSessionView =
        activeSession == null && windowSessions.length > 1;
    final String fullLeftMeta;
    if (activeSession != null) {
      fullLeftMeta =
          '${formatHrDuration(activeSession.activeDuration)} · ${series.validCount} samples';
    } else if (windowSessions.length == 1) {
      final only = windowSessions.first;
      fullLeftMeta =
          '${formatHrDuration(only.activeDuration)} · ${series.validCount} samples';
    } else {
      fullLeftMeta =
          '${windowSessions.length} workouts · ${series.validCount} samples';
    }

    const double leftReservedSize = 42.0;
    const double chartHeight = 185.0;
    const double plotHeight = chartHeight - 26.0;

    ({
      int count,
      double avgBpm,
      int minBpm,
      int maxBpm,
      double boundMinY,
      double boundMaxY,
    }) computeVisibleStats(TimeChartViewport viewport) {
      if (!viewport.isZoomed) {
        return (
          count: series.validCount,
          avgBpm: series.avgBpm,
          minBpm: series.minBpm,
          maxBpm: series.maxBpm,
          boundMinY: series.minBpm.toDouble(),
          boundMaxY: series.maxBpm.toDouble(),
        );
      }

      const eps = 1e-3;
      int weightedSum = 0;
      int totalWeight = 0;
      int visMin = 999;
      int visMax = 0;
      int count = 0;

      for (final s in series.spotSamples) {
        if (s == null) continue;
        final x = s.dateTime.millisecondsSinceEpoch.toDouble();
        if (x < viewport.viewMinX - eps || x > viewport.viewMaxX + eps) {
          continue;
        }
        count++;
        final w = s.samples > 0 ? s.samples : 1;
        weightedSum += s.avgBpm * w;
        totalWeight += w;
        final lo = s.minBpm > 0 ? math.min(s.minBpm, s.avgBpm) : s.avgBpm;
        final hi = s.maxBpm > 0 ? math.max(s.maxBpm, s.avgBpm) : s.avgBpm;
        if (lo < visMin) visMin = lo;
        if (hi > visMax) visMax = hi;
      }

      final minLineBounds = computeVisibleYBounds(
        series.minSpots,
        viewMinX: viewport.viewMinX,
        viewMaxX: viewport.viewMaxX,
      );
      final maxLineBounds = computeVisibleYBounds(
        series.maxSpots,
        viewMinX: viewport.viewMinX,
        viewMaxX: viewport.viewMaxX,
      );

      double boundMinY = series.minBpm.toDouble();
      double boundMaxY = series.maxBpm.toDouble();
      if (minLineBounds != null && maxLineBounds != null) {
        boundMinY = math.min(minLineBounds.minY, maxLineBounds.minY);
        boundMaxY = math.max(minLineBounds.maxY, maxLineBounds.maxY);
      } else if (count > 0) {
        boundMinY = visMin.toDouble();
        boundMaxY = visMax.toDouble();
      }

      return (
        count: count,
        avgBpm: totalWeight > 0 ? weightedSum / totalWeight : 0.0,
        minBpm: count > 0 ? visMin : series.minBpm,
        maxBpm: count > 0 ? visMax : series.maxBpm,
        boundMinY: boundMinY,
        boundMaxY: boundMaxY,
      );
    }

    return InteractiveTimeSeriesViewport(
      dataMinX: dataMinX,
      dataMaxX: dataMaxX,
      scrubSpots: series.avgSpots,
      leftReservedSize: leftReservedSize,
      chartHeight: chartHeight,
      zoomEnabled: series.validCount >= 2 && lastMs > firstMs,
      resetKey: (spanLabel, activeSession?.key),
      accentColor: _hrColor,
      chartDataBuilder: (context, viewport, activeSpotIndex) {
        final spanMs = viewport.viewSpan;
        final xInterval = pickCleanTimeIntervalMs(
          spanMs,
          allowSubMinute: true,
          maxTicks: spanMs < 5 * 60 * 1000.0 ? 4.5 : 5.2,
        );

        final vis = computeVisibleStats(viewport);
        final ySpan = math.max(10.0, vis.boundMaxY - vis.boundMinY);
        final minY = math.max(0.0, vis.boundMinY - ySpan * 0.15);
        final maxY = vis.boundMaxY + ySpan * 0.28;
        final yRange = maxY - minY;
        final yInterval = pickCleanYInterval(yRange, minStep: 5.0);

        final minBar = LineChartBarData(
          show: false,
          spots: series.minSpots,
          isCurved: false,
          barWidth: 0,
          dotData: const FlDotData(show: false),
          belowBarData: BarAreaData(show: false),
        );
        final maxBar = LineChartBarData(
          show: false,
          spots: series.maxSpots,
          isCurved: false,
          barWidth: 0,
          dotData: const FlDotData(show: false),
          belowBarData: BarAreaData(show: false),
        );
        final avgBar = LineChartBarData(
          spots: series.avgSpots,
          showingIndicators:
              activeSpotIndex != null ? [activeSpotIndex] : const [],
          isCurved: false,
          color: _hrColor,
          barWidth: 2.2,
          isStrokeCapRound: true,
          dotData: FlDotData(
            show: series.isolatedSpotXs.isNotEmpty,
            checkToShowDot: (spot, _) => series.isolatedSpotXs.contains(spot.x),
            getDotPainter: (spot, percent, bar, idx) => FlDotCirclePainter(
              radius: 3.2,
              color: _hrColor,
              strokeWidth: 1,
              strokeColor: Colors.white,
            ),
          ),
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
                    LineBarSpot(avgBar, 2, series.avgSpots[activeSpotIndex]),
                  ]),
                ]
              : const [],
          lineTouchData: LineTouchData(
            enabled: true,
            handleBuiltInTouches: false,
            getTouchLineEnd: (barData, spotIndex) {
              final spot = barData.spots[spotIndex];
              return spot.isNull() ? minY : spot.y;
            },
            getTouchLineStart: (barData, spotIndex) {
              final spot = barData.spots[spotIndex];
              return spot.isNull()
                  ? minY
                  : spot.y + (26.0 / plotHeight) * yRange;
            },
            getTouchedSpotIndicator: (barData, spotIndexes) => spotIndexes
                .map(
                  (_) => TouchedSpotIndicatorData(
                    const FlLine(
                      color: _hrColor,
                      strokeWidth: 2,
                    ),
                    FlDotData(
                      show: true,
                      getDotPainter: (spot, percent, bar, idx) =>
                          FlDotCirclePainter(
                        radius: 5,
                        color: _hrColor,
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
                final sample = (s.spotIndex >= 0 &&
                        s.spotIndex < series.spotSamples.length)
                    ? series.spotSamples[s.spotIndex]
                    : null;
                final dt = sample?.dateTime ??
                    DateTime.fromMillisecondsSinceEpoch(s.x.round());
                final dateTimeStr =
                    formatChartTooltipDateTime(dt, includeSeconds: true);
                final avgInt = sample?.avgBpm ?? s.y.round();
                final loInt = sample != null && sample.minBpm > 0
                    ? math.min(sample.minBpm, sample.avgBpm)
                    : avgInt;
                final hiInt = sample != null && sample.maxBpm > 0
                    ? math.max(sample.maxBpm, sample.avgBpm)
                    : avgInt;
                final hasSpread = hiInt > loInt;
                final sessionSuffix = multiSessionView && sample != null
                    ? ' · #${sample.sessionId}'
                    : '';

                return LineTooltipItem(
                  '$avgInt bpm\n',
                  const TextStyle(
                    color: _hrColor,
                    fontWeight: FontWeight.w700,
                    fontSize: 13.5,
                    fontFeatures: WatchTheme.tabular,
                  ),
                  children: [
                    if (hasSpread)
                      TextSpan(
                        text: '$loInt–$hiInt bpm\n',
                        style: const TextStyle(
                          color: WatchTheme.textPrimary,
                          fontWeight: FontWeight.w600,
                          fontSize: 11.5,
                          fontFeatures: WatchTheme.tabular,
                        ),
                      ),
                    TextSpan(
                      text: '$dateTimeStr$sessionSuffix',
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
                reservedSize: leftReservedSize,
                interval: yInterval,
                minIncluded: false,
                maxIncluded: false,
                getTitlesWidget: (val, meta) {
                  return Text(
                    val.toStringAsFixed(0),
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
          betweenBarsData: series.hasRangeBand
              ? [
                  BetweenBarsData(
                    fromIndex: 0,
                    toIndex: 1,
                    color: _hrColor.withValues(alpha: 0.16),
                  ),
                ]
              : const [],
          lineBarsData: [minBar, maxBar, avgBar],
        );
      },
      layoutBuilder: (context, viewport, activeSpotIndex, resetZoom, chart) {
        final vis = computeVisibleStats(viewport);
        final avgLabel = (viewport.isZoomed && vis.count == 0)
            ? 'Avg -- bpm'
            : 'Avg ${vis.avgBpm.round()} bpm';
        final leftMeta = viewport.isZoomed
            ? '${vis.count} in view'
            : fullLeftMeta;
        final minMaxLabel = (viewport.isZoomed && vis.count == 0)
            ? 'Min --  •  Max -- bpm'
            : 'Min ${vis.minBpm}  •  Max ${vis.maxBpm} bpm';

        return SettingsGroupCard(
          padding: const EdgeInsets.all(18),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Row(
                mainAxisAlignment: MainAxisAlignment.spaceBetween,
                children: [
                  Expanded(
                    child: Row(
                      children: [
                        const Icon(
                          Icons.favorite,
                          size: 17,
                          color: _hrColor,
                        ),
                        const SizedBox(width: 6),
                        Flexible(
                          child: Text(
                            activeSession != null
                                ? 'Heart Rate · #${activeSession.sessionId}'
                                : 'Heart Rate (bpm)',
                            overflow: TextOverflow.ellipsis,
                            style: const TextStyle(
                              fontSize: 15.5,
                              fontWeight: FontWeight.w600,
                              color: WatchTheme.textPrimary,
                            ),
                          ),
                        ),
                      ],
                    ),
                  ),
                  const SizedBox(width: 8),
                  Text(
                    avgLabel,
                    style: WatchTheme.monoValue(
                      fontSize: 17.5,
                      color: _hrColor,
                    ),
                  ),
                ],
              ),
              const SizedBox(height: 4),
              Row(
                mainAxisAlignment: MainAxisAlignment.spaceBetween,
                children: [
                  Flexible(
                    child: Text(
                      leftMeta,
                      overflow: TextOverflow.ellipsis,
                      style: WatchTheme.monoMicro(
                        fontSize: 13,
                        color: WatchTheme.textMuted,
                      ),
                    ),
                  ),
                  const SizedBox(width: 8),
                  Text(
                    minMaxLabel,
                    style: WatchTheme.monoMicro(
                      fontSize: 13,
                      color: WatchTheme.textMuted,
                    ),
                  ),
                ],
              ),
              const SizedBox(height: 10),
              if (windowSessions.length > 1)
                _buildSessionSelector(windowSessions, activeSession?.key, now)
              else
                _buildSingleSessionPill(windowSessions.first, now),
              if (series.hasRangeBand) ...[
                const SizedBox(height: 8),
                _buildLegendRow(),
              ],
              const SizedBox(height: 12),
              chart,
            ],
          ),
        );
      },
    );
  }

  Widget _buildEmptyCard(
    BuildContext context,
    List<HrWorkoutSession> allSessions,
    DateTime now,
  ) {
    final latest = allSessions.isNotEmpty ? allSessions.last : null;
    final String subtitle;
    if (latest == null) {
      subtitle = 'No workout heart rate recorded yet';
    } else {
      final sameDay = latest.startTime.year == now.year &&
          latest.startTime.month == now.month &&
          latest.startTime.day == now.day;
      final when = sameDay
          ? 'Today ${DateFormat('HH:mm').format(latest.startTime)}'
          : DateFormat('dd MMM HH:mm').format(latest.startTime);
      subtitle = 'No workouts in $spanLabel window · Last: $when';
    }

    return SettingsGroupCard(
      child: ListTile(
        contentPadding: const EdgeInsets.symmetric(horizontal: 16, vertical: 4),
        leading: const Icon(
          Icons.favorite_outline,
          size: 22,
          color: _hrColor,
        ),
        title: const Text(
          'Heart Rate (bpm)',
          style: TextStyle(
            fontSize: 15.5,
            fontWeight: FontWeight.w600,
            color: WatchTheme.textPrimary,
          ),
        ),
        subtitle: Text(
          subtitle,
          maxLines: 1,
          overflow: TextOverflow.ellipsis,
        ),
        trailing: (latest != null && onViewLatestSession != null)
            ? TextButton(
                onPressed: () => onViewLatestSession!(latest),
                child: const Text('View latest'),
              )
            : null,
      ),
    );
  }

  Widget _buildSessionSelector(
    List<HrWorkoutSession> windowSessions,
    SportsSessionKey? activeKey,
    DateTime now,
  ) {
    final newestFirst = windowSessions.reversed.toList();
    return SingleChildScrollView(
      scrollDirection: Axis.horizontal,
      child: Row(
        children: [
          ChoiceChip(
            label: Text('All (${windowSessions.length})'),
            selected: activeKey == null,
            showCheckmark: false,
            visualDensity: VisualDensity.compact,
            onSelected: (_) => onSelectSession(null),
          ),
          for (final s in newestFirst) ...[
            const SizedBox(width: 6),
            ChoiceChip(
              label: Text(_formatSessionChipLabel(s, now)),
              selected: activeKey == s.key,
              showCheckmark: false,
              visualDensity: VisualDensity.compact,
              onSelected: (_) => onSelectSession(
                activeKey == s.key ? null : s.key,
              ),
            ),
          ],
        ],
      ),
    );
  }

  Widget _buildSingleSessionPill(HrWorkoutSession s, DateTime now) {
    final sameDay = s.startTime.year == now.year &&
        s.startTime.month == now.month &&
        s.startTime.day == now.day;
    final startStr = sameDay
        ? 'Today ${DateFormat('HH:mm').format(s.startTime)}'
        : DateFormat('dd MMM HH:mm').format(s.startTime);
    final statusSuffix = s.isClosed ? '' : ' · In progress';

    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 5),
      decoration: BoxDecoration(
        color: WatchTheme.surfaceSubtle,
        borderRadius: BorderRadius.circular(999),
      ),
      child: Text(
        'Session #${s.sessionId} · $startStr$statusSuffix',
        style: WatchTheme.monoMicro(
          fontSize: 12,
          color: WatchTheme.textMuted,
        ),
      ),
    );
  }

  Widget _buildLegendRow() {
    return Row(
      children: [
        Container(
          width: 14,
          height: 2.5,
          decoration: BoxDecoration(
            color: _hrColor,
            borderRadius: BorderRadius.circular(2),
          ),
        ),
        const SizedBox(width: 5),
        Text(
          'Avg',
          style: WatchTheme.monoMicro(
            fontSize: 11.5,
            color: WatchTheme.textMuted,
          ),
        ),
        const SizedBox(width: 14),
        Container(
          width: 14,
          height: 10,
          decoration: BoxDecoration(
            color: _hrColor.withValues(alpha: 0.2),
            borderRadius: BorderRadius.circular(2),
          ),
        ),
        const SizedBox(width: 5),
        Text(
          'Min–Max band',
          style: WatchTheme.monoMicro(
            fontSize: 11.5,
            color: WatchTheme.textMuted,
          ),
        ),
      ],
    );
  }

  String _formatSessionChipLabel(HrWorkoutSession s, DateTime now) {
    final sameDay = s.startTime.year == now.year &&
        s.startTime.month == now.month &&
        s.startTime.day == now.day;
    final timeStr = sameDay
        ? DateFormat('HH:mm').format(s.startTime)
        : DateFormat('dd MMM').format(s.startTime);
    final durStr = formatHrDuration(s.activeDuration, compact: true);
    return '#${s.sessionId} · $timeStr ($durStr)';
  }
}
