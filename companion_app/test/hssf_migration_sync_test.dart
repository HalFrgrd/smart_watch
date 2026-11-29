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
}
