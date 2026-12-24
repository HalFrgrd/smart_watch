import 'package:fl_chart/fl_chart.dart';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:hasio_companion/models/hasio_models.dart';
import 'package:hasio_companion/services/hssf_store.dart';
import 'package:hasio_companion/theme/app_theme.dart';
import 'package:hasio_companion/widgets/clock_error_chart.dart';
import 'package:hasio_companion/widgets/heart_rate_chart_card.dart';
import 'package:hasio_companion/widgets/interactive_time_series_chart.dart';
import 'package:hasio_companion/widgets/telemetry_series_chart_card.dart';

void main() {
  group('TimeChartViewport', () {
    const startMs = 1700000000000.0;
    const oneHourMs = 3600000.0;
    const endMs = startMs + oneHourMs;

    test('starts full and zooms around focal anchor cleanly', () {
      final full = TimeChartViewport.full(
        dataMinX: startMs,
        dataMaxX: endMs,
      );
      expect(full.isZoomed, isFalse);
      expect(full.canZoom, isTrue);
      expect(full.zoomFactor, closeTo(1.0, 1e-6));

      // Zoom 2x anchored at 25% across the plot
      const anchorX = startMs + 0.25 * oneHourMs;
      final zoomed = full.zoomByFactor(2.0, focalFraction: 0.25);
      expect(zoomed.isZoomed, isTrue);
      expect(zoomed.zoomFactor, closeTo(2.0, 1e-3));
      expect(zoomed.viewSpan, closeTo(oneHourMs / 2.0, 1e-3));
      // Anchor timestamp stays at exact same 25% plot fraction
      expect(
        zoomed.viewMinX + 0.25 * zoomed.viewSpan,
        closeTo(anchorX, 1e-3),
      );
    });

    test('pans left and right clamped to data bounds without changing span', () {
      final full = TimeChartViewport.full(
        dataMinX: startMs,
        dataMaxX: endMs,
      );
      final zoomed = full.zoomByFactor(4.0, focalFraction: 0.5);
      final span = zoomed.viewSpan;

      // Drag right (+0.5 width) -> moves earlier in time
      final pannedLeft = zoomed.panByFraction(0.5);
      expect(pannedLeft.viewMinX, lessThan(zoomed.viewMinX));
      expect(pannedLeft.viewSpan, closeTo(span, 1e-3));

      // Pan far past left edge -> clamps at dataMinX
      final clampedLeft = zoomed.panByFraction(10.0);
      expect(clampedLeft.viewMinX, closeTo(startMs, 1e-3));
      expect(clampedLeft.viewMaxX, closeTo(startMs + span, 1e-3));

      // Pan far past right edge -> clamps at dataMaxX
      final clampedRight = clampedLeft.panByFraction(-10.0);
      expect(clampedRight.viewMaxX, closeTo(endMs, 1e-3));
      expect(clampedRight.viewMinX, closeTo(endMs - span, 1e-3));
    });

    test('snaps back to 1x when zoomed out near full range', () {
      final full = TimeChartViewport.full(
        dataMinX: startMs,
        dataMaxX: endMs,
      );
      final zoomed = full.zoomByFactor(2.0, focalFraction: 0.5);
      final backOut = zoomed.zoomByFactor(0.45, focalFraction: 0.5);
      expect(backOut.isZoomed, isFalse);
      expect(backOut.viewMinX, startMs);
      expect(backOut.viewMaxX, endMs);
    });

    test('reconcileDataBounds preserves zoomed window when live data arrives', () {
      final full = TimeChartViewport.full(
        dataMinX: startMs,
        dataMaxX: endMs,
      );
      final zoomed = full.zoomByFactor(4.0, focalFraction: 0.5);
      final updated = zoomed.reconcileDataBounds(
        newDataMinX: startMs,
        newDataMaxX: endMs + 60000.0,
        requestedMinSpanMs: 10000.0,
      );
      expect(updated.isZoomed, isTrue);
      expect(updated.viewMinX, closeTo(zoomed.viewMinX, 1e-3));
      expect(updated.viewMaxX, closeTo(zoomed.viewMaxX, 1e-3));
      expect(updated.dataMaxX, endMs + 60000.0);
    });
  });

  group('Visible bounds and nearest spot helpers', () {
    test('findNearestVisibleSpotIndex ignores nulls and out-of-view points', () {
      final spots = [
        const FlSpot(100, 10),
        const FlSpot(200, 20),
        FlSpot.nullSpot,
        const FlSpot(300, 30),
        const FlSpot(400, 40),
      ];

      expect(
        findNearestVisibleSpotIndex(
          spots,
          targetX: 280,
          viewMinX: 150,
          viewMaxX: 350,
        ),
        3,
      );
      // Empty gap between 200 and 300
      expect(
        findNearestVisibleSpotIndex(
          spots,
          targetX: 250,
          viewMinX: 210,
          viewMaxX: 290,
        ),
        isNull,
      );
    });

    test('computeVisibleYBounds includes interpolated boundary crossings', () {
      final spots = [
        const FlSpot(0, 0),
        const FlSpot(100, 100),
        const FlSpot(200, 20),
      ];

      final bounds = computeVisibleYBounds(
        spots,
        viewMinX: 50,
        viewMaxX: 150,
      );
      expect(bounds, isNotNull);
      expect(bounds!.visibleCount, 1); // Only (100, 100) lies strictly inside
      // Left crossing at x=50 -> y=50; peak at x=100 -> y=100; right crossing at x=150 -> y=60
      expect(bounds.minY, closeTo(50.0, 1e-6));
      expect(bounds.maxY, closeTo(100.0, 1e-6));
    });
  });

  group('Formatting helpers', () {
    test('formatChartTooltipDateTime includes date and time', () {
      final dt = DateTime(2026, 12, 23, 14, 35, 8);
      expect(formatChartTooltipDateTime(dt), '23 Dec 14:35:08');
      expect(
        formatChartTooltipDateTime(dt, includeSeconds: false),
        '23 Dec 14:35',
      );
    });

    test('formatChartXAxisTick adapts to interval scale', () {
      final dt = DateTime(2026, 12, 23, 14, 35, 8);
      expect(formatChartXAxisTick(dt, xIntervalMs: 86400000.0), '23 Dec');
      expect(formatChartXAxisTick(dt, xIntervalMs: 300000.0), '14:35');
      expect(formatChartXAxisTick(dt, xIntervalMs: 15000.0), '14:35:08');
    });

    test('formatZoomedWindowLabel omits repeated date on same calendar day', () {
      final a = DateTime(2026, 12, 23, 10, 15, 0);
      final b = DateTime(2026, 12, 23, 12, 45, 0);
      expect(
        formatZoomedWindowLabel(
          a.millisecondsSinceEpoch.toDouble(),
          b.millisecondsSinceEpoch.toDouble(),
        ),
        '23 Dec 10:15 – 12:45',
      );

      final c = DateTime(2026, 12, 24, 1, 20, 0);
      expect(
        formatZoomedWindowLabel(
          a.millisecondsSinceEpoch.toDouble(),
          c.millisecondsSinceEpoch.toDouble(),
        ),
        '23 Dec 10:15 – 24 Dec 01:20',
      );
    });
  });

  group('Interactive chart widgets', () {
    testWidgets(
      'TelemetrySeriesChartCard supports double-tap zoom, pan, reset, and long-press date+time popup',
      (tester) async {
        final base = DateTime(2026, 12, 23, 8, 0, 0);
        final items = List.generate(
          20,
          (i) => (
            time: base.add(Duration(minutes: i * 15)),
            value: 3800.0 + i * 10.0,
          ),
        );

        await tester.pumpWidget(
          MaterialApp(
            theme: WatchTheme.light(),
            home: Scaffold(
              body: TelemetrySeriesChartCard<({DateTime time, double value})>(
                title: 'Battery Voltage (mV)',
                items: items,
                timeSelector: (e) => e.time,
                valueSelector: (e) => e.value,
                unit: 'mV',
                decimals: 0,
              ),
            ),
          ),
        );

        LineChart readChart() =>
            tester.widget<LineChart>(find.byType(LineChart));

        final fullMinX = readChart().data.minX;
        final fullMaxX = readChart().data.maxX;
        final fullSpan = fullMaxX - fullMinX;

        // Not zoomed initially
        expect(find.textContaining('Reset'), findsNothing);
        expect(readChart().data.showingTooltipIndicators, isEmpty);

        // Double-tap chart to zoom in 2.5x
        final chartCenter = tester.getCenter(find.byType(LineChart));
        await tester.tapAt(chartCenter);
        await tester.pump(const Duration(milliseconds: 50));
        await tester.tapAt(chartCenter);
        await tester.pumpAndSettle();

        expect(find.textContaining('Reset'), findsOneWidget);
        final zoomedMinX = readChart().data.minX;
        final zoomedMaxX = readChart().data.maxX;
        expect(zoomedMaxX - zoomedMinX, closeTo(fullSpan / 2.5, fullSpan * 0.02));

        // 1-finger horizontal drag pans right (earlier timestamps)
        await tester.dragFrom(
          tester.getCenter(find.byType(LineChart)),
          const Offset(80, 0),
        );
        await tester.pumpAndSettle();
        expect(readChart().data.minX, lessThan(zoomedMinX));

        // Long-press + drag shows tooltip with date and time
        final gesture = await tester.startGesture(chartCenter);
        await tester.pump(const Duration(milliseconds: 350));
        final activeData = readChart().data;
        expect(activeData.showingTooltipIndicators, hasLength(1));

        final spots = activeData.showingTooltipIndicators.first.showingSpots;
        final tooltipItems = activeData
            .lineTouchData.touchTooltipData.getTooltipItems(spots);
        expect(tooltipItems, hasLength(1));
        final tooltipText = tooltipItems.first!.text +
            (tooltipItems.first!.children ?? const [])
                .map((s) => s.text ?? '')
                .join();
        expect(tooltipText, contains('mV'));
        expect(tooltipText, contains('23 Dec'));

        // Drag while holding updates selection, then release clears it
        await gesture.moveBy(const Offset(40, 0));
        await tester.pump();
        expect(readChart().data.showingTooltipIndicators, hasLength(1));
        await gesture.up();
        await tester.pumpAndSettle();
        expect(readChart().data.showingTooltipIndicators, isEmpty);

        // Tap Reset returns to 1x
        await tester.tap(find.textContaining('Reset'));
        await tester.pumpAndSettle();
        expect(find.textContaining('Reset'), findsNothing);
        expect(readChart().data.minX, closeTo(fullMinX, 1.0));
        expect(readChart().data.maxX, closeTo(fullMaxX, 1.0));
      },
    );

    testWidgets(
      'TelemetrySeriesChartCard supports two-finger pinch zoom and yields vertical scroll to ListView',
      (tester) async {
        final base = DateTime(2026, 12, 23, 8, 0, 0);
        final items = List.generate(
          24,
          (i) => (
            time: base.add(Duration(minutes: i * 10)),
            value: 20.0 + (i % 5),
          ),
        );
        final scrollCtrl = ScrollController();

        await tester.pumpWidget(
          MaterialApp(
            theme: WatchTheme.light(),
            home: Scaffold(
              body: ListView(
                controller: scrollCtrl,
                children: [
                  TelemetrySeriesChartCard<({DateTime time, double value})>(
                    title: 'Temperature (°C)',
                    items: items,
                    timeSelector: (e) => e.time,
                    valueSelector: (e) => e.value,
                    unit: '°C',
                    decimals: 2,
                  ),
                  const SizedBox(height: 1200),
                ],
              ),
            ),
          ),
        );

        final chartCenter = tester.getCenter(find.byType(LineChart));
        final fullSpan = tester.widget<LineChart>(find.byType(LineChart)).data.maxX -
            tester.widget<LineChart>(find.byType(LineChart)).data.minX;

        // Two-finger pinch apart zooms in
        final g1 = await tester.startGesture(chartCenter + const Offset(-30, 0));
        final g2 = await tester.startGesture(chartCenter + const Offset(30, 0));
        await tester.pump();
        await g1.moveBy(const Offset(-45, 0));
        await g2.moveBy(const Offset(45, 0));
        await tester.pump();
        await g1.up();
        await g2.up();
        await tester.pumpAndSettle();

        final zoomedSpan =
            tester.widget<LineChart>(find.byType(LineChart)).data.maxX -
                tester.widget<LineChart>(find.byType(LineChart)).data.minX;
        expect(zoomedSpan, lessThan(fullSpan * 0.6));
        expect(find.textContaining('Reset'), findsOneWidget);

        // Vertical drag starting on zoomed chart still scrolls the ListView
        await tester.dragFrom(
          tester.getCenter(find.byType(LineChart)),
          const Offset(0, -180),
        );
        await tester.pumpAndSettle();
        expect(scrollCtrl.offset, greaterThan(50.0));
        scrollCtrl.dispose();
      },
    );

    testWidgets(
      'ClockErrorChart behaves like telemetry charts (zoom, pan, long-press date+time popup)',
      (tester) async {
        final base = DateTime(2026, 12, 22, 20, 0, 0);
        final points = List.generate(
          16,
          (i) => HasioClockErrorPoint(
            timestamp: base.add(Duration(minutes: i * 30)),
            errorSec: (i == 0 ? 1.5 : 0.004 * (i - 8)),
            rttMs: 14.2,
            uncertaintyMs: 1.5,
            committed: i == 4 || i == 12,
          ),
        );

        await tester.pumpWidget(
          MaterialApp(
            theme: WatchTheme.light(),
            home: Scaffold(
              body: ClockErrorChart(points: points),
            ),
          ),
        );

        LineChart readChart() =>
            tester.widget<LineChart>(find.byType(LineChart));

        final fullSpan = readChart().data.maxX - readChart().data.minX;
        final chartCenter = tester.getCenter(find.byType(LineChart));

        // Double-tap to zoom in
        await tester.tapAt(chartCenter);
        await tester.pump(const Duration(milliseconds: 50));
        await tester.tapAt(chartCenter);
        await tester.pumpAndSettle();

        expect(find.textContaining('Reset'), findsOneWidget);
        expect(
          readChart().data.maxX - readChart().data.minX,
          closeTo(fullSpan / 2.5, fullSpan * 0.02),
        );

        // Long-press shows offset + date/time + RTT
        final gesture = await tester.startGesture(chartCenter);
        await tester.pump(const Duration(milliseconds: 350));
        final activeData = readChart().data;
        expect(activeData.showingTooltipIndicators, hasLength(1));

        final spots = activeData.showingTooltipIndicators.first.showingSpots;
        final tooltipItems = activeData
            .lineTouchData.touchTooltipData.getTooltipItems(spots);
        final tooltipText = tooltipItems.first!.text +
            (tooltipItems.first!.children ?? const [])
                .map((s) => s.text ?? '')
                .join();
        expect(tooltipText, contains('Dec'));
        expect(tooltipText, contains('RTT 14.2ms'));

        await gesture.up();
        await tester.pumpAndSettle();
        expect(readChart().data.showingTooltipIndicators, isEmpty);
      },
    );

    testWidgets(
      'HeartRateChartCard long-press popup includes date and time and zoom resets cleanly',
      (tester) async {
        final now = DateTime.now();
        final start = DateTime(now.year, now.month, now.day, 10, 0, 0);
        final samples = List.generate(
          20,
          (i) => HssfSportsHrSample(
            bootId: 1,
            tsMs: i * 5000,
            utcMs: start.add(Duration(seconds: i * 5)).millisecondsSinceEpoch,
            sessionId: 1,
            avgBpm: 130 + i,
            minBpm: 126 + i,
            maxBpm: 134 + i,
            samples: 5,
          ),
        );

        await tester.pumpWidget(
          MaterialApp(
            theme: WatchTheme.light(),
            home: Scaffold(
              body: HeartRateChartCard(
                allHrSamples: samples,
                allSportsEvents: const [],
                cutoff: null,
                spanLabel: 'All',
                selectedSession: null,
                onSelectSession: (_) {},
              ),
            ),
          ),
        );

        final chartCenter = tester.getCenter(find.byType(LineChart));

        // Double-tap zooms in
        await tester.tapAt(chartCenter);
        await tester.pump(const Duration(milliseconds: 50));
        await tester.tapAt(chartCenter);
        await tester.pumpAndSettle();
        expect(find.textContaining('Reset'), findsOneWidget);

        // Long-press shows HR + range + date/time
        final gesture = await tester.startGesture(chartCenter);
        await tester.pump(const Duration(milliseconds: 350));
        final activeData =
            tester.widget<LineChart>(find.byType(LineChart)).data;
        expect(activeData.showingTooltipIndicators, hasLength(1));

        final spots = activeData.showingTooltipIndicators.first.showingSpots;
        final tooltipItems = activeData
            .lineTouchData.touchTooltipData.getTooltipItems(spots);
        final tooltipText = tooltipItems.first!.text +
            (tooltipItems.first!.children ?? const [])
                .map((s) => s.text ?? '')
                .join();
        expect(tooltipText, contains('bpm'));
        // Contains month abbreviation from dd MMM HH:mm:ss
        expect(
          RegExp(r'\d{2} [A-Z][a-z]{2} \d{2}:\d{2}:\d{2}').hasMatch(tooltipText),
          isTrue,
        );

        await gesture.up();
        await tester.pumpAndSettle();
        expect(
          tester.widget<LineChart>(find.byType(LineChart)).data
              .showingTooltipIndicators,
          isEmpty,
        );
      },
    );
  });
}
