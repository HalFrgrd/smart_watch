import 'package:fl_chart/fl_chart.dart';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:hasio_companion/services/hssf_store.dart';
import 'package:hasio_companion/theme/app_theme.dart';
import 'package:hasio_companion/widgets/heart_rate_chart_card.dart';

void main() {
  final baseTime = DateTime.utc(2026, 11, 30, 12, 0, 0);
  int utcAt(int offsetSec) =>
      baseTime.add(Duration(seconds: offsetSec)).millisecondsSinceEpoch;

  HssfSportsHrSample hr({
    int bootId = 1,
    int sessionId = 1,
    required int offsetSec,
    required int avg,
    int? min,
    int? max,
    int samples = 5,
  }) {
    return HssfSportsHrSample(
      bootId: bootId,
      tsMs: offsetSec * 1000,
      utcMs: utcAt(offsetSec),
      sessionId: sessionId,
      avgBpm: avg,
      minBpm: min ?? avg,
      maxBpm: max ?? avg,
      samples: samples,
    );
  }

  HssfSportsEventSample ev({
    int bootId = 1,
    int sessionId = 1,
    required int offsetSec,
    required String event,
  }) {
    return HssfSportsEventSample(
      bootId: bootId,
      tsMs: offsetSec * 1000,
      utcMs: utcAt(offsetSec),
      sessionId: sessionId,
      event: event,
    );
  }

  group('buildHrWorkoutSessions', () {
    test('excludes discarded sessions per (bootId, sessionId) and computes stats', () {
      final events = [
        // Boot 1, session 1: discarded
        ev(bootId: 1, sessionId: 1, offsetSec: 0, event: 'START'),
        ev(bootId: 1, sessionId: 1, offsetSec: 15, event: 'DISCARD'),
        // Boot 2, session 1: saved with pause
        ev(bootId: 2, sessionId: 1, offsetSec: 100, event: 'START'),
        ev(bootId: 2, sessionId: 1, offsetSec: 130, event: 'PAUSE'),
        ev(bootId: 2, sessionId: 1, offsetSec: 150, event: 'RESUME'),
        ev(bootId: 2, sessionId: 1, offsetSec: 180, event: 'END'),
      ];

      final samples = [
        hr(bootId: 1, sessionId: 1, offsetSec: 5, avg: 120, min: 118, max: 122),
        hr(bootId: 2, sessionId: 1, offsetSec: 105, avg: 140, min: 136, max: 144, samples: 5),
        hr(bootId: 2, sessionId: 1, offsetSec: 130, avg: 160, min: 155, max: 165, samples: 5),
        hr(bootId: 2, sessionId: 1, offsetSec: 180, avg: 150, min: 148, max: 152, samples: 2),
      ];

      final sessions = buildHrWorkoutSessions(samples, events);
      expect(sessions, hasLength(1));

      final s = sessions.single;
      expect(s.bootId, 2);
      expect(s.sessionId, 1);
      expect(s.isClosed, isTrue);
      // Active duration: (130 - 100) + (180 - 150) = 60s
      expect(s.activeDuration, const Duration(seconds: 60));
      // Weighted avg: (140*5 + 160*5 + 150*2) / 12 = 1800 / 12 = 150.0
      expect(s.avgBpm, closeTo(150.0, 0.01));
      expect(s.minBpm, 136);
      expect(s.maxBpm, 165);
    });
  });

  group('buildHeartRateChartSeries', () {
    test('breaks lines across pauses without detaching flushed partial bucket', () {
      final events = [
        ev(sessionId: 4, offsetSec: 0, event: 'START'),
        // Partial bucket flushed at exact same ms as PAUSE (t=13s)
        ev(sessionId: 4, offsetSec: 13, event: 'PAUSE'),
        // Short 3-second pause (< 20s gap threshold)
        ev(sessionId: 4, offsetSec: 16, event: 'RESUME'),
        // Partial bucket flushed at exact same ms as END (t=26s)
        ev(sessionId: 4, offsetSec: 26, event: 'END'),
      ];

      final samples = [
        hr(sessionId: 4, offsetSec: 5, avg: 130, min: 128, max: 132),
        hr(sessionId: 4, offsetSec: 10, avg: 135, min: 133, max: 138),
        hr(sessionId: 4, offsetSec: 13, avg: 140, min: 138, max: 142, samples: 3),
        hr(sessionId: 4, offsetSec: 21, avg: 132, min: 130, max: 135),
        hr(sessionId: 4, offsetSec: 26, avg: 136, min: 134, max: 139),
      ];

      final series = buildHeartRateChartSeries(samples, events);
      // Expect: [5, 10, 13, nullSpot, 21, 26] -> length 6
      expect(series.avgSpots, hasLength(6));
      expect(series.minSpots, hasLength(6));
      expect(series.maxSpots, hasLength(6));
      expect(series.spotSamples, hasLength(6));
      expect(series.avgSpots[0].isNotNull(), isTrue);
      expect(series.avgSpots[1].isNotNull(), isTrue);
      expect(series.avgSpots[2].isNotNull(), isTrue);
      expect(series.avgSpots[3], FlSpot.nullSpot);
      expect(series.minSpots[3], FlSpot.nullSpot);
      expect(series.maxSpots[3], FlSpot.nullSpot);
      expect(series.spotSamples[3], isNull);
      expect(series.avgSpots[4].isNotNull(), isTrue);
      expect(series.avgSpots[5].isNotNull(), isTrue);
      expect(series.hasRangeBand, isTrue);
      expect(series.isolatedSpotXs, isEmpty);
    });

    test('breaks lines across sessions and gaps > 20s and marks isolated points', () {
      final samples = [
        hr(sessionId: 1, offsetSec: 5, avg: 120),
        // >20s gap inside same session
        hr(sessionId: 1, offsetSec: 40, avg: 125),
        // Different session only 5s later
        hr(sessionId: 2, offsetSec: 45, avg: 150),
      ];

      final series = buildHeartRateChartSeries(samples, const []);
      // Expect: [s0, null, s1, null, s2] -> all 3 points are isolated
      expect(series.avgSpots, hasLength(5));
      expect(series.avgSpots[1], FlSpot.nullSpot);
      expect(series.avgSpots[3], FlSpot.nullSpot);
      expect(series.isolatedSpotXs, hasLength(3));
      expect(series.hasRangeBand, isFalse);
    });
  });

  group('HeartRateChartCard widget', () {
    testWidgets('shows View latest action when workouts are outside cutoff',
        (tester) async {
      final oldTime = DateTime.now().subtract(const Duration(hours: 12));
      final samples = [
        HssfSportsHrSample(
          bootId: 3,
          tsMs: 5000,
          utcMs: oldTime.millisecondsSinceEpoch,
          sessionId: 7,
          avgBpm: 145,
          minBpm: 140,
          maxBpm: 150,
          samples: 5,
        ),
      ];
      HrWorkoutSession? viewed;

      await tester.pumpWidget(
        MaterialApp(
          theme: WatchTheme.light(),
          home: Scaffold(
            body: HeartRateChartCard(
              allHrSamples: samples,
              allSportsEvents: const [],
              cutoff: DateTime.now().subtract(const Duration(hours: 6)),
              spanLabel: '6h',
              selectedSession: null,
              onSelectSession: (_) {},
              onViewLatestSession: (s) => viewed = s,
            ),
          ),
        ),
      );

      expect(find.text('Heart Rate (bpm)'), findsOneWidget);
      expect(find.text('View latest'), findsOneWidget);
      await tester.tap(find.text('View latest'));
      expect(viewed?.sessionId, 7);
    });

    testWidgets('renders session selector and switches active workout session',
        (tester) async {
      final now = DateTime.now();
      final s1Start = now.subtract(const Duration(minutes: 40));
      final s2Start = now.subtract(const Duration(minutes: 10));

      final samples = [
        HssfSportsHrSample(
          bootId: 1,
          tsMs: 5000,
          utcMs: s1Start.millisecondsSinceEpoch,
          sessionId: 10,
          avgBpm: 130,
          minBpm: 125,
          maxBpm: 135,
          samples: 5,
        ),
        HssfSportsHrSample(
          bootId: 1,
          tsMs: 10000,
          utcMs: s1Start.add(const Duration(seconds: 5)).millisecondsSinceEpoch,
          sessionId: 10,
          avgBpm: 134,
          minBpm: 130,
          maxBpm: 138,
          samples: 5,
        ),
        HssfSportsHrSample(
          bootId: 1,
          tsMs: 5000,
          utcMs: s2Start.millisecondsSinceEpoch,
          sessionId: 11,
          avgBpm: 160,
          minBpm: 155,
          maxBpm: 165,
          samples: 5,
        ),
        HssfSportsHrSample(
          bootId: 1,
          tsMs: 10000,
          utcMs: s2Start.add(const Duration(seconds: 5)).millisecondsSinceEpoch,
          sessionId: 11,
          avgBpm: 164,
          minBpm: 160,
          maxBpm: 168,
          samples: 5,
        ),
      ];

      SportsSessionKey? selected;

      await tester.pumpWidget(
        MaterialApp(
          theme: WatchTheme.light(),
          home: Scaffold(
            body: StatefulBuilder(
              builder: (context, setState) => HeartRateChartCard(
                allHrSamples: samples,
                allSportsEvents: const [],
                cutoff: now.subtract(const Duration(hours: 6)),
                spanLabel: '6h',
                selectedSession: selected,
                onSelectSession: (k) => setState(() => selected = k),
              ),
            ),
          ),
        ),
      );

      expect(find.text('All (2)'), findsOneWidget);
      expect(find.text('Min–Max band'), findsOneWidget);
      expect(find.byType(LineChart), findsOneWidget);

      final session11Chip = find.textContaining('#11 ·');
      expect(session11Chip, findsOneWidget);
      await tester.tap(session11Chip);
      await tester.pumpAndSettle();

      expect(selected, (bootId: 1, sessionId: 11));
      expect(find.text('Heart Rate · #11'), findsOneWidget);
    });
  });
}
