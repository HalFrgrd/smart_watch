import 'dart:io';
import 'dart:typed_data';
import 'package:flutter_test/flutter_test.dart';
import 'package:hssf/hssf.dart';
import 'package:hasio_companion/services/hssf_store.dart';

const _watchSchemas = [
  HssfUserSchemaDef(
    id: HasioHssfIds.sht41,
    payloadLength: 12,
    bodySpec: 'sht41;ts:i64;temp_c_x100:i16;rh_pct_x100:u16',
  ),
  HssfUserSchemaDef(
    id: HasioHssfIds.bmi270Steps,
    payloadLength: 12,
    bodySpec: 'bmi270_steps;ts:i64;steps:u16;activity:u8;dur_s:u8',
  ),
  HssfUserSchemaDef(
    id: HasioHssfIds.npm1300Power,
    payloadLength: 12,
    bodySpec: 'npm1300_power;ts:i64;vbat_mv:u16;soc_pct:u8;usb_present:bool',
  ),
  HssfUserSchemaDef(
    id: HasioHssfIds.sportsSessionEvent,
    payloadLength: 20,
    bodySpec: 'sports_session_event;ts:i64;session_id:u32;event:char[8]',
  ),
  HssfUserSchemaDef(
    id: HasioHssfIds.sportsSessionHr,
    payloadLength: 16,
    bodySpec:
        'sports_session_hr;ts:i64;session_id:u32;avg_bpm:u8;min_bpm:u8;max_bpm:u8;samples:u8',
  ),
];

void main() {
  test(
    'Watch binary HSSF chunk mirroring + incremental tail append + CRC verification',
    () async {
      final tempDir = Directory.systemTemp.createTempSync('hasio_hssf_test_');
      try {
        final store = HssfStore(tempDir);
        await store.initAndLoad();
        expect(store.watchSyncCursor, (bootId: 0, fileSeq: 0, byteOffset: 0));

        const int baseSec = 1795800000;

        // 1. Stream a sealed segment (Boot #2) in 234-byte BLE chunks
        final boot2Writer = HssfWriter(
          deviceId: '56F7DE79C0307371',
          bootId: 2,
          fileSeq: 0,
          fwVer: 'deadbeef',
          deviceDescription: 'SmartWatch rev13',
          relTimeUnits: 'ms',
          tzOffsetMins: 60,
          userSchemas: _watchSchemas,
        );
        boot2Writer.appendTimeSync(
          ts: 5000,
          unixUtc: (baseSec + 3600) * 1000,
          src: 'BLE',
        );
        for (int m = 0; m < 2; m++) {
          final ts = (65 + m * 60) * 1000;
          final pPwr = Uint8List(12);
          ByteData.sublistView(pPwr)
            ..setInt64(0, ts, Endian.little)
            ..setUint16(8, 4010 - m * 5, Endian.little)
            ..setUint8(10, 88 - m)
            ..setUint8(11, 0);
          boot2Writer.appendPayload(HasioHssfIds.npm1300Power, pPwr);

          final pEnv = Uint8List(12);
          ByteData.sublistView(pEnv)
            ..setInt64(0, ts, Endian.little)
            ..setInt16(8, -125 + m * 50, Endian.little)
            ..setUint16(10, 6410, Endian.little);
          boot2Writer.appendPayload(HasioHssfIds.sht41, pEnv);
        }
        final boot2Bytes = boot2Writer.close(
          ts: 130000,
          utcTs: (baseSec + 3725) * 1000,
          reason: 'REBOOT',
        );

        expect(
          store.beginSegmentSync(
            bootId: 2,
            fileSeq: 0,
            startOffset: 0,
            targetSize: boot2Bytes.length,
          ),
          isTrue,
        );
        for (int off = 0; off < boot2Bytes.length; off += 234) {
          final end = (off + 234 < boot2Bytes.length)
              ? (off + 234)
              : boot2Bytes.length;
          expect(
            store.appendSegmentChunk(
              bootId: 2,
              fileSeq: 0,
              offset: off,
              data: Uint8List.sublistView(boot2Bytes, off, end),
            ),
            isTrue,
          );
        }

        // 2. Stream active Boot #3 (initial flush without summary)
        final boot3Writer = HssfWriter(
          deviceId: '56F7DE79C0307371',
          bootId: 3,
          fileSeq: 0,
          fwVer: 'hssf_v1',
          deviceDescription: 'SmartWatch rev13',
          relTimeUnits: 'ms',
          tzOffsetMins: 60,
          userSchemas: _watchSchemas,
        );
        boot3Writer.appendTimeSync(
          ts: 1000,
          unixUtc: (baseSec + 7200) * 1000,
          src: 'RTC',
        );
        final p3a = Uint8List(12);
        ByteData.sublistView(p3a)
          ..setInt64(0, 60000, Endian.little)
          ..setUint16(8, 3990, Endian.little)
          ..setUint8(10, 85)
          ..setUint8(11, 0);
        boot3Writer.appendPayload(HasioHssfIds.npm1300Power, p3a);
        final boot3Part1 = boot3Writer.toFlushedBytes(60000);

        expect(
          store.beginSegmentSync(
            bootId: 3,
            fileSeq: 0,
            startOffset: 0,
            targetSize: boot3Part1.length,
          ),
          isTrue,
        );
        expect(
          store.appendSegmentChunk(
            bootId: 3,
            fileSeq: 0,
            offset: 0,
            data: boot3Part1,
          ),
          isTrue,
        );
        store.finishSyncSession();

        expect(store.segments.length, 2);
        expect(store.powerSamples.length, 3);
        expect(store.envSamples.length, 2);
        expect(store.envSamples.first.tempC, closeTo(-1.25, 0.001));
        expect(
          store.watchSyncCursor,
          (bootId: 3, fileSeq: 0, byteOffset: boot3Part1.length),
        );

        // 3. Watch appends another sample + closes Boot #3 -> incremental tail sync!
        final p3b = Uint8List(12);
        ByteData.sublistView(p3b)
          ..setInt64(0, 120000, Endian.little)
          ..setUint16(8, 3985, Endian.little)
          ..setUint8(10, 84)
          ..setUint8(11, 0);
        boot3Writer.appendPayload(HasioHssfIds.npm1300Power, p3b);
        final boot3Full = boot3Writer.close(
          ts: 125000,
          utcTs: (baseSec + 7325) * 1000,
          reason: 'SHIPOFF',
        );

        final cursor = store.watchSyncCursor;
        expect(
          store.beginSegmentSync(
            bootId: 3,
            fileSeq: 0,
            startOffset: cursor.byteOffset,
            targetSize: boot3Full.length,
          ),
          isTrue,
        );
        expect(
          store.appendSegmentChunk(
            bootId: 3,
            fileSeq: 0,
            offset: cursor.byteOffset,
            data: Uint8List.sublistView(boot3Full, cursor.byteOffset),
          ),
          isTrue,
        );
        store.finishSyncSession();

        final mirroredBoot3 =
            File('${tempDir.path}/b00003_000.hssf').readAsBytesSync();
        expect(mirroredBoot3, equals(boot3Full));
        expect(store.allCrcsValid, isTrue);
        expect(store.segments.last.cleanlyClosed, isTrue);
        expect(store.segments.last.closeReason, 'SHIPOFF');
        expect(store.powerSamples.length, 4);
      } finally {
        if (tempDir.existsSync()) {
          tempDir.deleteSync(recursive: true);
        }
      }
    },
  );

  test(
    'Decodes sports_session_event (rec_19) and sports_session_hr (rec_20) records',
    () async {
      final tempDir = Directory.systemTemp.createTempSync('hasio_sports_hssf_');
      try {
        final store = HssfStore(tempDir);
        await store.initAndLoad();

        const int baseSec = 1796000000;
        final writer = HssfWriter(
          deviceId: '56F7DE79C0307371',
          bootId: 7,
          fileSeq: 0,
          fwVer: 'sports1',
          deviceDescription: 'SmartWatch rev13',
          relTimeUnits: 'ms',
          tzOffsetMins: 0,
          userSchemas: _watchSchemas,
        );
        writer.appendTimeSync(
          ts: 1000,
          unixUtc: baseSec * 1000,
          src: 'BLE',
        );

        Uint8List makeSportsEvent(int tsMs, int sid, String event) {
          final b = Uint8List(20);
          ByteData.sublistView(b)
            ..setInt64(0, tsMs, Endian.little)
            ..setUint32(8, sid, Endian.little);
          final codes = event.codeUnits;
          for (int i = 0; i < codes.length && i < 8; i++) {
            b[12 + i] = codes[i];
          }
          return b;
        }

        Uint8List makeSportsHr(
          int tsMs,
          int sid,
          int avg,
          int min,
          int max,
          int samples,
        ) {
          final b = Uint8List(16);
          ByteData.sublistView(b)
            ..setInt64(0, tsMs, Endian.little)
            ..setUint32(8, sid, Endian.little)
            ..setUint8(12, avg)
            ..setUint8(13, min)
            ..setUint8(14, max)
            ..setUint8(15, samples);
          return b;
        }

        writer.appendPayload(
          HasioHssfIds.sportsSessionEvent,
          makeSportsEvent(10000, 1, 'START'),
        );
        writer.appendPayload(
          HasioHssfIds.sportsSessionHr,
          makeSportsHr(15000, 1, 148, 144, 152, 5),
        );
        writer.appendPayload(
          HasioHssfIds.sportsSessionEvent,
          makeSportsEvent(20000, 1, 'PAUSE'),
        );
        writer.appendPayload(
          HasioHssfIds.sportsSessionEvent,
          makeSportsEvent(30000, 1, 'RESUME'),
        );
        writer.appendPayload(
          HasioHssfIds.sportsSessionHr,
          makeSportsHr(35000, 1, 156, 153, 160, 5),
        );
        writer.appendPayload(
          HasioHssfIds.sportsSessionEvent,
          makeSportsEvent(40000, 1, 'END'),
        );
        writer.appendPayload(
          HasioHssfIds.sportsSessionEvent,
          makeSportsEvent(50000, 2, 'START'),
        );
        writer.appendPayload(
          HasioHssfIds.sportsSessionEvent,
          makeSportsEvent(55000, 2, 'DISCARD'),
        );

        final bytes = writer.close(
          ts: 60000,
          utcTs: (baseSec + 59) * 1000,
          reason: 'CHKPT',
        );

        expect(
          store.beginSegmentSync(
            bootId: 7,
            fileSeq: 0,
            startOffset: 0,
            targetSize: bytes.length,
          ),
          isTrue,
        );
        expect(
          store.appendSegmentChunk(
            bootId: 7,
            fileSeq: 0,
            offset: 0,
            data: bytes,
          ),
          isTrue,
        );
        store.finishSyncSession();

        expect(store.allCrcsValid, isTrue);
        expect(store.sportsEvents.length, 6);
        expect(
          store.sportsEvents.map((e) => '${e.sessionId}:${e.event}').toList(),
          ['1:START', '1:PAUSE', '1:RESUME', '1:END', '2:START', '2:DISCARD'],
        );
        expect(store.sportsHrSamples.length, 2);
        expect(store.sportsHrSamples[0].sessionId, 1);
        expect(store.sportsHrSamples[0].avgBpm, 148);
        expect(store.sportsHrSamples[0].minBpm, 144);
        expect(store.sportsHrSamples[0].maxBpm, 152);
        expect(store.sportsHrSamples[0].samples, 5);
        expect(store.sportsHrSamples[1].avgBpm, 156);

        final evtEntries = store.inspectorEntries
            .where((e) => e.recordId == HasioHssfIds.sportsSessionEvent)
            .toList();
        expect(evtEntries.first.summaryText, 'Session #1 · START');
        expect(evtEntries.last.summaryText, 'Session #2 · DISCARD');
        final hrEntries = store.inspectorEntries
            .where((e) => e.recordId == HasioHssfIds.sportsSessionHr)
            .toList();
        expect(hrEntries.first.summaryText, '148 bpm (144–152 · 5s) · #1');
      } finally {
        if (tempDir.existsSync()) {
          tempDir.deleteSync(recursive: true);
        }
      }
    },
  );
}
