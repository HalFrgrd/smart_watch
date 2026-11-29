import 'package:flutter_test/flutter_test.dart';
import 'package:hasio_companion/screens/telemetry_screen.dart';
import 'package:hasio_companion/services/hasio_ble_service.dart';
import 'package:hasio_companion/services/hssf_store.dart';

HssfStepsSample _stepAt(DateTime localDt, int steps, {int bootId = 1}) {
  final utcMs = localDt.toUtc().millisecondsSinceEpoch;
  return HssfStepsSample(
    bootId: bootId,
    tsMs: utcMs,
    utcMs: utcMs,
    steps: steps,
    activityCode: steps > 0 ? 1 : 0,
    durSec: 60,
  );
}

void main() {
  group('formatHssfSegmentTimeSpan', () {
    final now = DateTime(2026, 11, 29, 19, 15, 0);

    test('omits repeated date when first and last are on the same past day', () {
      final first = DateTime(2026, 11, 28, 9, 15);
      final last = DateTime(2026, 11, 28, 21, 40);
      expect(
        formatHssfSegmentTimeSpan(first, last, now),
        '28 Nov 09:15 → 21:40',
      );
    });

    test('shows HH:mm:ss without date when both are today', () {
      final first = DateTime(2026, 11, 29, 8, 5, 12);
      final last = DateTime(2026, 11, 29, 19, 10, 45);
      expect(
        formatHssfSegmentTimeSpan(first, last, now),
        '08:05:12 → 19:10:45',
      );
    });

    test('shows both dates when spanning across midnight', () {
      final first = DateTime(2026, 11, 28, 22, 10);
      final last = DateTime(2026, 11, 29, 8, 30);
      expect(
        formatHssfSegmentTimeSpan(first, last, now),
        '28 Nov 22:10 → 29 Nov 08:30',
      );
    });
  });

  group('buildCumulativeDailySteps', () {
    test('accumulates daily and resets cleanly to 0 at local midnight', () {
      final samples = [
        _stepAt(DateTime(2026, 11, 28, 10, 0), 100),
        _stepAt(DateTime(2026, 11, 28, 18, 0), 250),
        _stepAt(DateTime(2026, 11, 29, 0, 1), 15),
        _stepAt(DateTime(2026, 11, 29, 8, 30), 400),
      ];

      final pts = buildCumulativeDailySteps(samples);
      expect(pts, [
        (time: DateTime(2026, 11, 28, 10, 0), cumulativeSteps: 100.0),
        (time: DateTime(2026, 11, 28, 18, 0), cumulativeSteps: 350.0),
        (time: DateTime(2026, 11, 28, 23, 59, 59), cumulativeSteps: 350.0),
        (time: DateTime(2026, 11, 29, 0, 0), cumulativeSteps: 0.0),
        (time: DateTime(2026, 11, 29, 0, 1), cumulativeSteps: 15.0),
        (time: DateTime(2026, 11, 29, 8, 30), cumulativeSteps: 415.0),
      ]);
    });

    test('preserves true running daily total when filtered to a short window', () {
      final samples = [
        _stepAt(DateTime(2026, 11, 29, 8, 0), 1200),
        _stepAt(DateTime(2026, 11, 29, 13, 0), 800),
        _stepAt(DateTime(2026, 11, 29, 17, 30), 300),
        _stepAt(DateTime(2026, 11, 29, 18, 15), 200),
      ];

      final pts = buildCumulativeDailySteps(
        samples,
        cutoff: DateTime(2026, 11, 29, 17, 0),
      );
      expect(pts, [
        (time: DateTime(2026, 11, 29, 17, 30), cumulativeSteps: 2300.0),
        (time: DateTime(2026, 11, 29, 18, 15), cumulativeSteps: 2500.0),
      ]);
    });

    test('avoids duplicate timestamps when a sample falls exactly at midnight', () {
      final samples = [
        _stepAt(DateTime(2026, 11, 28, 23, 55), 500),
        _stepAt(DateTime(2026, 11, 29, 0, 0), 0),
        _stepAt(DateTime(2026, 11, 29, 0, 1), 10),
      ];

      final pts = buildCumulativeDailySteps(samples);
      expect(pts, [
        (time: DateTime(2026, 11, 28, 23, 55), cumulativeSteps: 500.0),
        (time: DateTime(2026, 11, 28, 23, 59, 59), cumulativeSteps: 500.0),
        (time: DateTime(2026, 11, 29, 0, 0), cumulativeSteps: 0.0),
        (time: DateTime(2026, 11, 29, 0, 1), cumulativeSteps: 10.0),
      ]);
    });

    test('handles skipped full days cleanly', () {
      final samples = [
        _stepAt(DateTime(2026, 11, 26, 15, 0), 3000),
        _stepAt(DateTime(2026, 11, 28, 9, 0), 500),
      ];

      final pts = buildCumulativeDailySteps(samples);
      expect(pts, [
        (time: DateTime(2026, 11, 26, 15, 0), cumulativeSteps: 3000.0),
        (time: DateTime(2026, 11, 26, 23, 59, 59), cumulativeSteps: 3000.0),
        (time: DateTime(2026, 11, 27, 0, 0), cumulativeSteps: 0.0),
        (time: DateTime(2026, 11, 28, 0, 0), cumulativeSteps: 0.0),
        (time: DateTime(2026, 11, 28, 9, 0), cumulativeSteps: 500.0),
      ]);
    });
  });

  group('formatRelativeTimeAgo', () {
    final now = DateTime(2026, 11, 29, 19, 30, 0);

    test('formats seconds, minutes, hours, and days', () {
      expect(
        formatRelativeTimeAgo(now, now.subtract(const Duration(seconds: 42))),
        '42s ago',
      );
      expect(
        formatRelativeTimeAgo(
          now,
          now.subtract(const Duration(minutes: 7, seconds: 15)),
        ),
        '7m 15s ago',
      );
      expect(
        formatRelativeTimeAgo(
          now,
          now.subtract(const Duration(hours: 3, minutes: 20)),
        ),
        '3h 20m ago',
      );
      expect(
        formatRelativeTimeAgo(
          now,
          now.subtract(const Duration(days: 2, hours: 5)),
        ),
        '2d 5h ago',
      );
    });
  });

  group('HasioBleService reconnect interval helpers', () {
    final now = DateTime(2026, 11, 29, 19, 30, 0);

    test('isIntervalDue respects disabled, null, elapsed, and clock rollback', () {
      expect(HasioBleService.isIntervalDue(null, 0, now: now), isFalse);
      expect(HasioBleService.isIntervalDue(null, 30, now: now), isTrue);
      expect(
        HasioBleService.isIntervalDue(
          now.subtract(const Duration(minutes: 10)),
          30,
          now: now,
        ),
        isFalse,
      );
      expect(
        HasioBleService.isIntervalDue(
          now.subtract(const Duration(minutes: 30)),
          30,
          now: now,
        ),
        isTrue,
      );
      expect(
        HasioBleService.isIntervalDue(
          now.add(const Duration(minutes: 5)),
          30,
          now: now,
        ),
        isTrue,
      );
    });

    test('remainingUntilDue aligns timer to remaining window and floors at 1s', () {
      expect(
        HasioBleService.remainingUntilDue(null, 30, now: now),
        const Duration(minutes: 30),
      );
      expect(
        HasioBleService.remainingUntilDue(
          now.subtract(const Duration(minutes: 12)),
          30,
          now: now,
        ),
        const Duration(minutes: 18),
      );
      expect(
        HasioBleService.remainingUntilDue(
          now.subtract(const Duration(minutes: 29, seconds: 59, milliseconds: 800)),
          30,
          now: now,
        ),
        const Duration(seconds: 1),
      );
      expect(
        HasioBleService.remainingUntilDue(
          now.subtract(const Duration(minutes: 45)),
          30,
          now: now,
        ),
        const Duration(minutes: 30),
      );
    });
  });

  group('classifyHssfSegmentState', () {
    HssfSegmentSummary mkSeg({
      bool crcValid = true,
      bool cleanlyClosed = false,
      bool truncated = false,
      String? closeReason,
    }) =>
        HssfSegmentSummary(
          fileName: 'b00120_000.hssf',
          filePath: '/tmp/b00120_000.hssf',
          bootId: 120,
          fileSeq: 0,
          byteSize: 2048,
          deviceId: 'DEV',
          fwVer: '3fb9f5*',
          tzOffsetMins: 0,
          headerCrc32: 0x12345678,
          dataOffset: 560,
          rawHeaderText: '',
          recordCount: 10,
          verifiedCheckpoints: 1,
          crcValid: crcValid,
          cleanlyClosed: cleanlyClosed,
          truncated: truncated,
          closeReason: closeReason,
        );

    test('labels newest open or CHKPT segment as ACTIVE, terminal as SEALED', () {
      expect(
        classifyHssfSegmentState(mkSeg(), isNewest: true).badge,
        'ACTIVE',
      );
      final chk = classifyHssfSegmentState(
        mkSeg(cleanlyClosed: true, closeReason: 'CHKPT'),
        isNewest: true,
      );
      expect(chk.state, HssfSegmentDisplayState.active);
      expect(chk.badge, 'ACTIVE');
      expect(chk.detailLabel, 'Active (checkpointed)');

      final rot = classifyHssfSegmentState(
        mkSeg(cleanlyClosed: true, closeReason: 'ROTATE'),
        isNewest: true,
      );
      expect(rot.state, HssfSegmentDisplayState.sealed);
      expect(rot.badge, 'SEALED (ROTATE)');
    });

    test('labels older segments as SEALED or UNSEALED, never ACTIVE', () {
      final oldOpen = classifyHssfSegmentState(mkSeg(), isNewest: false);
      expect(oldOpen.state, HssfSegmentDisplayState.unsealed);
      expect(oldOpen.badge, 'UNSEALED');

      final oldChk = classifyHssfSegmentState(
        mkSeg(cleanlyClosed: true, closeReason: 'CHKPT'),
        isNewest: false,
      );
      expect(oldChk.state, HssfSegmentDisplayState.sealed);
      expect(oldChk.badge, 'SEALED');

      final oldMig = classifyHssfSegmentState(
        mkSeg(cleanlyClosed: true, closeReason: 'MIGRATE'),
        isNewest: false,
      );
      expect(oldMig.badge, 'SEALED');

      final oldShip = classifyHssfSegmentState(
        mkSeg(cleanlyClosed: true, closeReason: 'SHIPOFF'),
        isNewest: false,
      );
      expect(oldShip.badge, 'SEALED (SHIPOFF)');

      final badCrc = classifyHssfSegmentState(
        mkSeg(crcValid: false),
        isNewest: false,
      );
      expect(badCrc.state, HssfSegmentDisplayState.crcError);
      expect(badCrc.badge, 'CRC ERR');
    });
  });
}
