import 'dart:typed_data';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:hasio_companion/screens/hssf_segment_detail_screen.dart';
import 'package:hasio_companion/screens/telemetry_screen.dart';
import 'package:hasio_companion/services/hssf_store.dart';
import 'package:hasio_companion/theme/app_theme.dart';
import 'package:hssf/hssf.dart';

HssfSegmentSummary _mkSeg({
  required String fileName,
  int bootId = 163,
  int fileSeq = 2,
  int byteSize = 4096,
  DateTime? firstDateTime,
  DateTime? lastDateTime,
  String rawHeaderText = '',
  int recordCount = 3,
}) {
  return HssfSegmentSummary(
    fileName: fileName,
    filePath: '/nonexistent/$fileName',
    bootId: bootId,
    fileSeq: fileSeq,
    byteSize: byteSize,
    deviceId: '56F7DE79C0307371',
    fwVer: 'bd93af*',
    tzOffsetMins: 60,
    headerCrc32: 0xDEADBEEF,
    dataOffset: 560,
    rawHeaderText: rawHeaderText,
    recordCount: recordCount,
    verifiedCheckpoints: 2,
    crcValid: true,
    cleanlyClosed: false,
    truncated: false,
    firstDateTime: firstDateTime,
    lastDateTime: lastDateTime,
  );
}

HssfInspectorEntry _mkEntry({
  required int recordId,
  required String recordName,
  required String summaryText,
  required DateTime dt,
  required int byteOffset,
  required HssfRecordSchema schema,
  Uint8List? rawPayload,
}) {
  final utcMs = dt.toUtc().millisecondsSinceEpoch;
  return HssfInspectorEntry(
    segmentFileName: 'b00163_002.hssf',
    bootId: 163,
    fileSeq: 2,
    recordId: recordId,
    recordName: recordName,
    byteOffset: byteOffset,
    wireLength: schema.wireLength,
    tsMs: byteOffset * 1000,
    utcMs: utcMs,
    summaryText: summaryText,
    rawPayload: rawPayload ?? Uint8List(schema.payloadLength),
    schema: schema,
  );
}

Uint8List _mkShtPayload({
  required int tsMs,
  required int tempX100,
  required int rhX100,
}) {
  final bytes = Uint8List(12);
  final bd = ByteData.sublistView(bytes);
  bd.setInt64(0, tsMs, Endian.little);
  bd.setInt16(8, tempX100, Endian.little);
  bd.setUint16(10, rhX100, Endian.little);
  return bytes;
}

void main() {
  final shtSchema = HssfRecordSchema.parse(
    HasioHssfIds.sht41,
    '12;sht41;ts:i64;temp_c_x100:i16;rh_pct_x100:u16',
  );
  final pwrSchema = HssfRecordSchema.parse(
    HasioHssfIds.npm1300Power,
    '12;npm1300_power;ts:i64;vbat_mv:u16;soc_pct:u8;usb_present:u8',
  );

  group('filterHssfSegmentsBySpan', () {
    final now = DateTime(2026, 12, 7, 18, 0, 0);
    final oldSeg = _mkSeg(
      fileName: 'b00160_000.hssf',
      bootId: 160,
      firstDateTime: now.subtract(const Duration(days: 3)),
      lastDateTime: now.subtract(const Duration(days: 2)),
    );
    final recentSeg = _mkSeg(
      fileName: 'b00162_000.hssf',
      bootId: 162,
      firstDateTime: now.subtract(const Duration(hours: 5)),
      lastDateTime: now.subtract(const Duration(hours: 2)),
    );
    final activeSeg = _mkSeg(
      fileName: 'b00163_000.hssf',
      bootId: 163,
      firstDateTime: now.subtract(const Duration(minutes: 45)),
      lastDateTime: now.subtract(const Duration(minutes: 2)),
    );
    final all = [oldSeg, recentSeg, activeSeg];

    test('filters segments by 1h, 6h, 7d, and All newest-first', () {
      expect(
        filterHssfSegmentsBySpan(all, TelemetrySpan.h1, now: now)
            .map((s) => s.fileName),
        ['b00163_000.hssf'],
      );
      expect(
        filterHssfSegmentsBySpan(all, TelemetrySpan.h6, now: now)
            .map((s) => s.fileName),
        ['b00163_000.hssf', 'b00162_000.hssf'],
      );
      expect(
        filterHssfSegmentsBySpan(all, TelemetrySpan.d7, now: now)
            .map((s) => s.fileName),
        ['b00163_000.hssf', 'b00162_000.hssf', 'b00160_000.hssf'],
      );
      expect(
        filterHssfSegmentsBySpan(all, TelemetrySpan.all, now: now)
            .map((s) => s.fileName),
        ['b00163_000.hssf', 'b00162_000.hssf', 'b00160_000.hssf'],
      );
    });
  });

  group('HssfStore.parseHeaderText & filterAndSortHssfSegmentRecords', () {
    test('parses metadata and record schemas cleanly', () {
      const raw = '''
device_id=56F7DE79C0307371
fw_ver=bd93af*
boot_id=163
file_seq=2
rel_time_units=ms
tz_offset_mins=60
rec_16=12;sht41;ts:i64;temp_c_x100:i16;rh_pct_x100:u16
rec_18=12;npm1300_power;ts:i64;vbat_mv:u16;soc_pct:u8;usb_present:u8
''';
      final parsed = HssfStore.parseHeaderText(raw);
      expect(parsed.metadata['device_id'], '56F7DE79C0307371');
      expect(parsed.metadata['fw_ver'], 'bd93af*');
      expect(parsed.schemas.map((s) => s.id), [16, 18]);
      expect(parsed.schemas.first.fields.map((f) => f.name), [
        'ts',
        'temp_c_x100',
        'rh_pct_x100',
      ]);
      expect(formatHssfMetadataValue('tz_offset_mins', '60'), 'UTC+01:00');
      expect(formatHssfMetadataValue('tz_offset_mins', '-330'), 'UTC-05:30');
    });

    test('filters by type and sorts ascending and descending by time', () {
      final t1 = DateTime(2026, 12, 7, 17, 0, 0);
      final t2 = DateTime(2026, 12, 7, 17, 5, 0);
      final t3 = DateTime(2026, 12, 7, 17, 10, 0);
      final entries = [
        _mkEntry(
          recordId: HasioHssfIds.sht41,
          recordName: 'sht41',
          summaryText: '21.00 °C · 50.0% RH',
          dt: t1,
          byteOffset: 560,
          schema: shtSchema,
        ),
        _mkEntry(
          recordId: HasioHssfIds.npm1300Power,
          recordName: 'npm1300_power',
          summaryText: '85% · 4.100 V',
          dt: t2,
          byteOffset: 573,
          schema: pwrSchema,
        ),
        _mkEntry(
          recordId: HasioHssfIds.sht41,
          recordName: 'sht41',
          summaryText: '22.50 °C · 48.0% RH',
          dt: t3,
          byteOffset: 586,
          schema: shtSchema,
        ),
      ];

      final desc = filterAndSortHssfSegmentRecords(entries, ascending: false);
      expect(desc.map((e) => e.byteOffset), [586, 573, 560]);

      final asc = filterAndSortHssfSegmentRecords(entries, ascending: true);
      expect(asc.map((e) => e.byteOffset), [560, 573, 586]);

      final shtOnlyAsc = filterAndSortHssfSegmentRecords(
        entries,
        recordIdFilter: HasioHssfIds.sht41,
        ascending: true,
      );
      expect(shtOnlyAsc.map((e) => e.byteOffset), [560, 586]);
    });

    test('formatDecodedRecordFields renders scaled sht41 values with raw context', () {
      final entry = _mkEntry(
        recordId: HasioHssfIds.sht41,
        recordName: 'sht41',
        summaryText: '29.24 °C · 43.7% RH',
        dt: DateTime(2026, 12, 7, 17, 52, 33),
        byteOffset: 35977,
        schema: shtSchema,
        rawPayload: _mkShtPayload(
          tsMs: 52939287,
          tempX100: 2924,
          rhX100: 4374,
        ),
      );
      final rows = formatDecodedRecordFields(entry);
      expect(rows.map((r) => r.label), ['Uptime', 'Temperature', 'Humidity']);
      expect(rows[1].value, '29.24 °C');
      expect(rows[1].raw, '2924');
      expect(rows[2].value, '43.74% RH');
      expect(rows[2].raw, '4374');
    });
  });

  testWidgets(
      'HssfSegmentDetailScreen collapses header by default, filters/sorts records, and opens detail sheet',
      (tester) async {
    const rawHeader = '''
device_id=56F7DE79C0307371
fw_ver=bd93af*
boot_id=163
file_seq=2
rel_time_units=ms
tz_offset_mins=60
rec_16=12;sht41;ts:i64;temp_c_x100:i16;rh_pct_x100:u16
rec_18=12;npm1300_power;ts:i64;vbat_mv:u16;soc_pct:u8;usb_present:u8
''';

    final t1 = DateTime(2026, 12, 7, 17, 0, 0);
    final t2 = DateTime(2026, 12, 7, 17, 10, 0);
    final records = [
      _mkEntry(
        recordId: HasioHssfIds.sht41,
        recordName: 'sht41',
        summaryText: 'OLD_SHT_SAMPLE',
        dt: t1,
        byteOffset: 560,
        schema: shtSchema,
        rawPayload: _mkShtPayload(
          tsMs: 52939287,
          tempX100: 2924,
          rhX100: 4374,
        ),
      ),
      _mkEntry(
        recordId: HasioHssfIds.npm1300Power,
        recordName: 'npm1300_power',
        summaryText: 'NEW_PWR_SAMPLE',
        dt: t2,
        byteOffset: 573,
        schema: pwrSchema,
      ),
    ];

    final seg = _mkSeg(
      fileName: 'b00163_002.hssf',
      bootId: 163,
      fileSeq: 2,
      rawHeaderText: rawHeader,
      recordCount: 2,
      firstDateTime: t1,
      lastDateTime: t2,
    );

    await tester.pumpWidget(
      MaterialApp(
        theme: WatchTheme.light(),
        home: HssfSegmentDetailScreen(
          segment: seg,
          isNewest: true,
          initialRecords: records,
        ),
      ),
    );
    await tester.pumpAndSettle();

    // Separate Boot and Seq rows, no Header CRC32, no data_offset, no Open / Active.
    expect(find.text('Boot'), findsOneWidget);
    expect(find.text('#163'), findsOneWidget);
    expect(find.text('Seq'), findsOneWidget);
    expect(find.text('2'), findsNWidgets(2)); // Seq=2 and Records=2
    expect(find.text('Boot / Seq'), findsNothing);
    expect(find.text('Header CRC32'), findsNothing);
    expect(find.textContaining('data_offset'), findsNothing);
    expect(find.textContaining('Open / Active'), findsNothing);

    // Header starts collapsed so Records are immediately visible without scrolling.
    expect(find.text('RECORD SCHEMAS'), findsNothing);
    expect(find.text('Newest first'), findsOneWidget);
    expect(find.text('OLD_SHT_SAMPLE'), findsOneWidget);
    expect(find.text('NEW_PWR_SAMPLE'), findsOneWidget);

    // Default is descending (newest first): NEW_PWR_SAMPLE appears above OLD_SHT_SAMPLE.
    expect(
      tester.getTopLeft(find.text('NEW_PWR_SAMPLE')).dy,
      lessThan(tester.getTopLeft(find.text('OLD_SHT_SAMPLE')).dy),
    );

    // Expand HSSF Header and confirm flat formatted metadata + schemas.
    await tester.tap(find.text('HSSF Header'));
    await tester.pumpAndSettle();
    expect(find.text('Device ID'), findsOneWidget);
    expect(find.text('56F7DE79C0307371'), findsOneWidget);
    expect(find.text('UTC+01:00'), findsOneWidget);
    expect(find.text('RECORD SCHEMAS'), findsOneWidget);
    expect(find.text('ts:i64  temp_c_x100:i16  rh_pct_x100:u16'), findsOneWidget);
    expect(find.textContaining('rec_16=12;sht41;ts:i64'), findsNothing);

    // Collapse Header again so records are in view.
    await tester.tap(find.text('HSSF Header'));
    await tester.pumpAndSettle();

    // Toggle sort to ascending (oldest first).
    await tester.tap(find.text('Newest first'));
    await tester.pumpAndSettle();
    expect(find.text('Oldest first'), findsOneWidget);
    expect(
      tester.getTopLeft(find.text('OLD_SHT_SAMPLE')).dy,
      lessThan(tester.getTopLeft(find.text('NEW_PWR_SAMPLE')).dy),
    );

    // Filter to sht41 only.
    await tester.tap(find.text('sht41 (1)'));
    await tester.pumpAndSettle();
    expect(find.text('OLD_SHT_SAMPLE'), findsOneWidget);
    expect(find.text('NEW_PWR_SAMPLE'), findsNothing);

    // Tap record to open full-width detail bottom sheet with scaled values and no raw Schema line.
    await tester.tap(find.text('OLD_SHT_SAMPLE'));
    await tester.pumpAndSettle();
    expect(find.text('29.24 °C'), findsOneWidget);
    expect(find.text('43.74% RH'), findsOneWidget);
    expect(find.text('WIRE BYTES (HEX)'), findsOneWidget);
    expect(find.textContaining('Schema: rec_'), findsNothing);
    expect(find.text('Segment'), findsNothing);
  });
}
